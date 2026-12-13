"""Measure one receiver-local RC request against read-only OSD framebuffer samples.

No screenshot encoder, pixel export, daemon, persistent hook or framebuffer writes.
The sampled region must contain static OSD and exclude live video/clocks.
This observes framebuffer memory, not HDMI presentation or an external display.
"""
import argparse
import fcntl
import json
import mmap
import os
from pathlib import Path
import struct
import time
import urllib.request
import xml.etree.ElementTree as ET
import zlib

KEYS=(103,108,105,106,407,412,139,174,352)

def require(value,message):
    if not value:
        raise ValueError(message)

def measure(key,roi,timeout=3,backend='evdev'):
    require(key in KEYS,'Navigation key required')
    require(Path('/proc/stb/info/vumodel').read_text().strip()=='duo','Original Duo required')
    require(Path('/etc/magicbox-release').read_text().startswith('Magic Box OS 2.'),'Native OS required')
    require(struct.calcsize('P')==4,'Expected receiver 32-bit framebuffer ABI')
    require(backend in ('evdev','http'),'Unsupported input backend')
    descriptor=os.open('/dev/fb0',os.O_RDONLY)
    mapped=None
    try:
        variable=bytearray(160)
        fixed=bytearray(68)
        fcntl.ioctl(descriptor,0x4600,variable,True)
        fcntl.ioctl(descriptor,0x4602,fixed,True)
        width,height,virtual_width,virtual_height,xoff,yoff,bpp,_=struct.unpack_from('<8I',variable)
        length=struct.unpack_from('<I',fixed,20)[0]
        stride=struct.unpack_from('<I',fixed,44)[0]
        require(bpp==32 and 640<=width<=1920 and 360<=height<=1080,'Unexpected OSD geometry')
        require(width*4<=stride<=16384 and 0<length<=64*1024**2,'Unexpected framebuffer bounds')
        x,y,w,h=roi
        require(0<=x<1280 and 0<=y<720 and w>=16 and h>=16 and x+w<=1280 and y+h<=720,'Invalid region')
        x,y,w,h=x*width//1280,y*height//720,w*width//1280,h*height//720
        require((yoff+y+h)*stride<=length and (xoff+x+w)*4<=stride,'Region outside framebuffer')
        mapped=mmap.mmap(descriptor,length,access=mmap.ACCESS_READ)
        def sample():
            begin=time.monotonic()
            current=bytearray(160)
            fcntl.ioctl(descriptor,0x4600,current,True)
            now=struct.unpack_from('<8I',current)
            require(now[:4]==(width,height,virtual_width,virtual_height) and now[6]==bpp,'OSD geometry changed')
            xx,yy=now[4],now[5]
            require((yy+y+h)*stride<=length and (xx+x+w)*4<=stride,'Panned region outside framebuffer')
            checksum=0
            for line in range(y,y+h,max(1,height//45)):
                start=(yy+line)*stride+(xx+x)*4
                row=mapped[start:start+w*4]
                # Sample all four channels on a sparse pixel grid in C slices.
                for channel in range(4):
                    checksum=zlib.crc32(row[channel::max(4,width//80*4)],checksum)
            return checksum,(time.monotonic()-begin)*1000
        baseline,cost=sample()
        for _ in range(2):
            time.sleep(.015)
            current,_=sample()
            require(current==baseline,'OSD region is moving before the key')
        result=dict(scope=__doc__.strip(),key=key,input_backend=backend,roi_1280x720=list(roi),geometry=dict(width=width,height=height,stride=stride,bpp=bpp),
            baseline_sample_ms=cost,first_visible_change_ms=None,sampled_stable_roi_ms=None,hdmi_verified=False,all_menus_verified=False)
        begin=time.monotonic()
        result['input_started_monotonic']=begin
        if backend=='http':
            with urllib.request.urlopen('http://127.0.0.1/web/remotecontrol?command='+str(key),timeout=3) as response:
                reply=ET.fromstring(response.read(8192))
            require(reply.tag=='e2remotecontrol' and reply.findtext('e2result','').lower()=='true','Local RC rejected')
            result['local_rc_http_ms']=(time.monotonic()-begin)*1000
        else:
            # Use the same Linux input device as the physical remote. A single
            # packet contains press+release; always release again on an error.
            require(Path('/sys/class/input/event0/device/name').read_text().strip()=='dreambox advanced remote control (native)','RC input identity changed')
            event_fd=os.open('/dev/input/event0',os.O_WRONLY|os.O_NONBLOCK)
            seconds=int(time.time())
            micros=int((time.time()%1)*1000000)
            sync=struct.pack('<IIHHi',seconds,micros,0,0,0)
            release=struct.pack('<IIHHi',seconds,micros,1,key,0)+sync
            packet=struct.pack('<IIHHi',seconds,micros,1,key,1)+sync+release
            try:
                require(os.write(event_fd,packet)==len(packet),'Partial RC event injection')
            except BaseException:
                os.write(event_fd,release)
                raise
            finally:
                os.close(event_fd)
        result['input_submit_ms']=(time.monotonic()-begin)*1000
        previous=None
        unchanged_since=None
        while time.monotonic()-begin<timeout:
            current,cost=sample()
            elapsed=(time.monotonic()-begin)*1000
            result['max_sample_ms']=max(result.get('max_sample_ms',0),cost)
            if current!=baseline:
                if result['first_visible_change_ms'] is None:
                    result['first_visible_change_ms']=elapsed
                if current!=previous:
                    unchanged_since=time.monotonic()
                elif unchanged_since is not None and time.monotonic()-unchanged_since>=.025:
                    result['sampled_stable_roi_ms']=elapsed
                    break
                previous=current
            else:
                previous=None
                unchanged_since=None
            time.sleep(.002)
        result['first_change_under500ms']=result['first_visible_change_ms'] is not None and result['first_visible_change_ms']<=500
        result['sampled_stable_roi_under500ms']=result['sampled_stable_roi_ms'] is not None and result['sampled_stable_roi_ms']<=500
        return result
    finally:
        if mapped is not None:
            mapped.close()
        os.close(descriptor)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--key',type=int,choices=KEYS,required=True)
    parser.add_argument('--roi',type=int,nargs=4,required=True)
    parser.add_argument('--backend',choices=('evdev','http'),default='evdev')
    args=parser.parse_args()
    print('MAGICBOX_FRAMEBUFFER_TRANSITION='+json.dumps(measure(args.key,tuple(args.roi),backend=args.backend)))
