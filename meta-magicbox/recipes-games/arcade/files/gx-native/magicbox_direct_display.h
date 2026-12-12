/* Hardware-acknowledged VSync backend; every accepted frame is presented. */
#ifndef MAGICBOX_VSYNC_DISPLAY_H
#define MAGICBOX_VSYNC_DISPLAY_H
#include "presentprotocol.h"
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cerrno>
#include <stdexcept>
#include <string>
static inline void mbDirectCopy(void *destination,const void *source,size_t bytes){
#if defined(__mips__) && !defined(__mips_soft_float)
 auto *target=static_cast<uint8_t*>(destination);const auto *input=static_cast<const uint8_t*>(source);size_t off=0;
 if(!(reinterpret_cast<uintptr_t>(target)&7)&&!(reinterpret_cast<uintptr_t>(input)&3)){
  for(;off+32<=bytes;off+=32){
   asm volatile("lwc1 $f0,0(%0)\n\tlwc1 $f1,4(%0)\n\tlwc1 $f2,8(%0)\n\tlwc1 $f3,12(%0)\n\t"
    "lwc1 $f4,16(%0)\n\tlwc1 $f5,20(%0)\n\tlwc1 $f6,24(%0)\n\tlwc1 $f7,28(%0)\n\t"
    "sdc1 $f0,0(%1)\n\tsdc1 $f2,8(%1)\n\tsdc1 $f4,16(%1)\n\tsdc1 $f6,24(%1)"
    ::"r"(input+off),"r"(target+off):"$f0","$f1","$f2","$f3","$f4","$f5","$f6","$f7","memory");
  }
  memcpy(target+off,input+off,bytes-off);return;
 }
#endif
 memcpy(destination,source,bytes);
}
inline int mbPresentWriterFd=-1;
inline int mbPresentInputLagFd=-1;
inline uint32_t mbPresentLeaseOffset=0,mbPresentLeaseBytes=0;
// Presenter input.reserved[0] advertises support for this blit flag.
inline constexpr uint32_t mbPresentPortraitViewport=1;
inline constexpr uint32_t mbPresentScanlinesActive=2;
inline void mbSetPresentLease(int fd,uint32_t offset,uint32_t size){
 if(fd<3||size<7*1024*1024)throw std::runtime_error("Missing native display lease");
 mbPresentWriterFd=fd;mbPresentLeaseOffset=offset;mbPresentLeaseBytes=size;
}
class MBDirectDisplay {
 int presenter=-1,fb=-1;uint8_t *memory=nullptr;size_t bytes=0;bool active=false;
 mb_present_start configuration{};mb_present_input input{};unsigned nextSlot=1;uint32_t lastSequence=0;bool awaiting=false;
 static void require(bool value,const char *what){
  if(!value)throw std::runtime_error(std::string(what)+": "+strerror(errno));
 }
 void cleanup()noexcept{
  if(mbPresentInputLagFd==presenter)mbPresentInputLagFd=-1;
  if(active&&ioctl(presenter,MB_PRESENT_STOP))fprintf(stderr,"VSYNC_RESTORE_ERROR %s\n",strerror(errno));
  active=false;
  if(memory&&memory!=MAP_FAILED){munmap(memory,bytes);memory=nullptr;}
  if(fb>=0){close(fb);fb=-1;}
  if(presenter>=0){close(presenter);presenter=-1;}
 }
 public:
 MBDirectDisplay(){
  try{
   require(mbPresentWriterFd>=3&&mbPresentLeaseBytes>=7*1024*1024,"Require native display lease");
   presenter=fcntl(mbPresentWriterFd,F_DUPFD_CLOEXEC,3);require(presenter>=0,"Duplicate native VSync lease");
   close(mbPresentWriterFd);mbPresentWriterFd=-1;
   fb=open("/dev/fb0",O_RDWR|O_CLOEXEC);require(fb>=0,"Open framebuffer");
   fb_fix_screeninfo fixed{};require(!ioctl(fb,FBIOGET_FSCREENINFO,&fixed),"Read framebuffer");bytes=fixed.smem_len;
   memory=static_cast<uint8_t*>(mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fb,0));require(memory!=MAP_FAILED,"Map framebuffer");
   configuration.version=MB_PRESENT_VERSION;configuration.width=960;configuration.height=720;configuration.target_format=34;
   configuration.lease_offset=mbPresentLeaseOffset;configuration.lease_bytes=mbPresentLeaseBytes;
   require(!ioctl(presenter,MB_PRESENT_START,&configuration),"Start native VSync presenter");active=true;
   require(!ioctl(presenter,MB_PRESENT_INPUT,&input),"Read native GPU input arena");
   require(input.pitch==2048&&input.width==512&&input.height==512&&input.palette_offset+1024<=bytes&&input.offset>=mbPresentLeaseOffset&&input.palette_offset+1024<=mbPresentLeaseOffset+mbPresentLeaseBytes,"Native GPU arena bounds");
   if(input.reserved[0]&MB_PRESENT_INPUT_LAG_ACTIVE)mbPresentInputLagFd=presenter;
   fprintf(stderr,"VSYNC_DISPLAY_READY canvas=960x720 source=%u palette=%u\n",input.offset,input.palette_offset);
  }catch(...){cleanup();throw;}
 }
 ~MBDirectDisplay(){cleanup();}
 bool portraitViewport() const { return input.reserved[0]&mbPresentPortraitViewport; }
 bool scanlines() const { return input.reserved[0]&mbPresentScanlinesActive; }
 bool cpu1Input() const { return input.reserved[0]&MB_PRESENT_CPU1_INPUT; }
 bool uploadAhead() const { return input.reserved[0]&MB_PRESENT_UPLOAD_AHEAD; }
 void upload(const void *data,unsigned w,unsigned h,size_t pitch,unsigned format,const uint32_t *palette){
  const unsigned pixelBytes=palette?1:format==1?4:2;
  require(data&&w&&h&&w<=512&&h<=512&&format<=2&&pitch>=w*pixelBytes,"Native GPU frame");
  for(unsigned y=0;y<h;++y)mbDirectCopy(memory+input.offset+y*input.pitch,static_cast<const uint8_t*>(data)+y*pitch,w*pixelBytes);
  if(palette){
   alignas(64) uint32_t opaque[256];for(unsigned n=0;n<256;++n)opaque[n]=palette[n]|0xff000000U;
   mbDirectCopy(memory+input.palette_offset,opaque,sizeof(opaque));
  }
  __sync_synchronize();
 }
 void show(unsigned w,unsigned h,unsigned format,bool indexed,uint32_t sequence,bool portrait=false,bool cpu1=false,bool ahead=false){
  mb_present_blit frame{};frame.slot=nextSlot;frame.sequence=sequence;frame.width=w;frame.height=h;frame.format=indexed?3:format;
  if(portrait)frame.reserved[0]=mbPresentPortraitViewport;
  if(cpu1)frame.reserved[1]=MB_PRESENT_CPU1_INPUT;
  const unsigned command=ahead?MB_PRESENT_BLIT_AHEAD:MB_PRESENT_BLIT;
  require(!ioctl(presenter,command,&frame),"Native GPU/VSync frame acknowledgment");
  awaiting=ahead;nextSlot^=1;lastSequence=sequence;
 }
 void frame(const void *data,unsigned w,unsigned h,size_t pitch,unsigned format,const uint32_t *palette,uint32_t sequence,bool portrait=false,bool cpu1=false,bool ahead=false){
  upload(data,w,h,pitch,format,palette);
  show(w,h,format,palette!=nullptr,sequence,portrait,cpu1,ahead);
 }
 void sync(){
  if(awaiting){
   require(!ioctl(presenter,MB_PRESENT_DRAIN),"Drain pending hardware VSync");
   awaiting=false;
  }
  mb_present_status status{};
  require(!ioctl(presenter,MB_PRESENT_STATUS,&status),"Read native VSync completion");
  require(status.active&&status.submitted==status.presented&&status.last_sequence==lastSequence&&
   !status.unexpected_acks&&!status.bad_context,"Native VSync FIFO completion mismatch");
 }
};
#endif
