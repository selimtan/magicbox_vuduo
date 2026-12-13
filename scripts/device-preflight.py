"""Read receiver facts and keep a private config snapshot on this computer.

No flash writes, GUI restarts, package installation or tuner changes.
This is a configuration snapshot, not the final consistent full-system backup.
"""
import argparse
from datetime import datetime
from ftplib import error_perm
import hashlib
import json
from pathlib import Path
import sys
import urllib.request
import uuid
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/receiver'))
import device

FILES = (
    '/etc/enigma2/settings', '/etc/enigma2/lamedb', '/etc/enigma2/bouquets.tv',
    '/etc/enigma2/userbouquet.magicbox.tv', '/etc/enigma2/magicbox-iptv/account.json',
    '/etc/enigma2/magicbox-favorites/favorites.json', '/etc/enigma2/magicbox-tkgs/options.json',
    '/etc/enigma2/magicbox-tkgs/installed.json', '/etc/enigma2/magicbox-tkgs/last-auto.json',
    '/etc/network/interfaces', '/etc/hostname', '/etc/resolv.conf',
    '/etc/enigma2/timers.xml', '/etc/enigma2/autotimer.xml',
    '/etc/enigma2/blacklist', '/etc/enigma2/whitelist', '/etc/enigma2/bouquets.radio',
)


def require_frozen_receiver(facts):
    # Linux 3.9 also reports the legacy "rootfs / rootfs rw" placeholder.
    # Only the actual UBIFS mount describes the flash volume's freeze state.
    roots = [row for row in facts['storage'] if row['mount'] == '/' and
             not (row.get('source') == 'rootfs' and row.get('type') == 'rootfs')]
    if (facts['enigma_pids'] or len(roots) != 1 or not roots[0]['readonly'] or
            roots[0].get('source') != 'ubi0:rootfs' or roots[0].get('type') != 'ubifs' or
            not facts.get('enigma_config_on_root', False)):
        raise RuntimeError('A frozen snapshot requires stopped Enigma2 and a read-only root filesystem')


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--require-frozen', action='store_true')
args = parser.parse_args()

FACTS = r'''
import hashlib,json,os,pathlib,re,stat
def read(path):
    try:
        return pathlib.Path(path).read_text().strip()
    except OSError:
        return None
facts={'model':read('/proc/stb/info/model'),'vumodel':read('/proc/stb/info/vumodel'),
       'chipset':read('/proc/stb/info/chipset'),'kernel':os.uname().release,
       'mtd':read('/proc/mtd'),'cmdline':read('/proc/cmdline'),
       'mac':read('/sys/class/net/eth0/address'),'storage':[],'ubi':{},'mtd_geometry':{},'packages':{}}
for line in (read('/proc/mounts') or '').splitlines():
    source,path,kind,options,*rest=line.split()
    if path=='/' or path.startswith('/media/') or path in ('/var/volatile','/run'):
        path=path.replace(chr(92)+'040',' ')
        try:
            info=os.statvfs(path)
            facts['storage'].append({'mount':path,'source':source,'type':kind,
                'readonly':'ro' in options.split(','),'bytes':info.f_blocks*info.f_frsize,
                'available_bytes':info.f_bavail*info.f_frsize})
        except OSError:
            pass
for key in ('avail_eraseblocks','total_eraseblocks','bad_peb_count','reserved_for_bad','min_io_size','eraseblock_size'):
    facts['ubi'][key]=read('/sys/class/ubi/ubi0/'+key)
for name in ('mtd0','mtd1'):
    facts['mtd_geometry'][name]={key:read('/sys/class/mtd/'+name+'/'+key)
        for key in ('size','erasesize','writesize','subpagesize','bad_blocks')}
for block in (read('/var/lib/opkg/status') or '').split('\n\n'):
    fields=dict(line.split(': ',1) for line in block.splitlines() if ': ' in line and not line.startswith(' '))
    if fields.get('Package') in ('enigma2','ofgwrite'):
        facts['packages'][fields['Package']]={key:fields.get(key) for key in ('Version','Architecture','Status')}
facts['flash_tools']={}
for name in ('ofgwrite','ofgwrite_bin','ofgwrite_test'):
    path=pathlib.Path('/usr/bin')/name
    if path.is_file():
        facts['flash_tools'][name]={'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),'bytes':path.stat().st_size}
facts['config_modes']={}
root_device=os.stat('/').st_dev
facts['enigma_config_on_root']=os.stat('/etc/enigma2').st_dev==root_device
for path in CONFIG_FILES:
    try:
        info=os.stat(path)
        facts['config_modes'][path]=oct(stat.S_IMODE(info.st_mode))
        if path.startswith('/etc/enigma2/') and info.st_dev!=root_device:
            facts['enigma_config_on_root']=False
    except OSError:
        pass
facts['enigma_pids']=[]
for path in pathlib.Path('/proc').glob('[0-9]*/comm'):
    if read(str(path))=='enigma2':
        facts['enigma_pids'].append(int(path.parent.name))
print('MAGICBOX_PREFLIGHT_JSON='+json.dumps(facts,sort_keys=True))
'''

source = 'CONFIG_FILES='+repr(FILES)+'\n'+FACTS
output = device.script(source)
line = next(line for line in output.splitlines() if line.startswith('MAGICBOX_PREFLIGHT_JSON='))
facts = json.loads(line.split('=', 1)[1])
if args.require_frozen:
    require_frozen_receiver(facts)
facts['frozen_consistent_snapshot'] = args.require_frozen
facts['recording_timers_running'] = None
if not args.require_frozen:
    try:
        timers = ET.fromstring(urllib.request.urlopen('http://'+device.HOST+'/web/timerlist', timeout=15).read())
        facts['recording_timers_running'] = sum(timer.findtext('e2state') == '2' and timer.findtext('e2justplay') != '1'
                                                for timer in timers.findall('e2timer'))
    except Exception as error:
        facts['timer_check_error'] = type(error).__name__

folder = ROOT/'private'/('receiver-config-'+datetime.now().strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:6])
folder.mkdir(parents=True)
manifest = []
for remote in FILES:
    try:
        payload = device.get(remote)
    except error_perm as error:
        if str(error).startswith('550'):
            continue
        raise
    path = folder/'files'/remote.lstrip('/')
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(payload)
    manifest.append({'path':remote,'bytes':len(payload),'sha256':hashlib.sha256(payload).hexdigest(),
                     'mode':facts['config_modes'].get(remote)})
(folder/'facts.json').write_text(json.dumps(facts, indent=2)+'\n', encoding='utf-8')
(folder/'manifest.json').write_text(json.dumps({'scope':'configuration snapshot only',
    'frozen_consistent_snapshot':args.require_frozen,'files':manifest}, indent=2)+'\n', encoding='utf-8')
print(json.dumps({'vumodel':facts['vumodel'],'chipset':facts['chipset'],'kernel':facts['kernel'],
                  'running_recording_timers':facts['recording_timers_running'],
                  'configuration_files_saved':len(manifest),'private_snapshot':str(folder),
                  'frozen_consistent_snapshot':args.require_frozen}, ensure_ascii=False))
