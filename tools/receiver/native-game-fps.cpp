/* Read-only framebuffer observation of the native game's optional frame marker. */
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <cstring>
#include <sys/stat.h>
#include "gameprotocol.h"
static uint64_t now() { timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000000000+t.tv_nsec; }
static uint64_t cpuNow() { timespec t{};clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t);return uint64_t(t.tv_sec)*1000000000+t.tv_nsec; }
int main(int argc,char **argv) {
 if(argc!=3&&argc!=4&&argc!=6)return 2;
 const unsigned seconds=std::strtoul(argv[1],nullptr,10),expected=std::strtoul(argv[2],nullptr,10);
 if(seconds<5||seconds>45)return 3;
 const int fd=open("/dev/fb0",O_RDONLY|O_CLOEXEC);if(fd<0)return 4;
 fb_var_screeninfo v{};fb_fix_screeninfo f{};
 if(ioctl(fd,FBIOGET_VSCREENINFO,&v)||ioctl(fd,FBIOGET_FSCREENINFO,&f)||v.bits_per_pixel!=32)return 5;
 const auto *memory=static_cast<const uint8_t*>(mmap(nullptr,f.smem_len,PROT_READ,MAP_SHARED,fd,0));if(memory==MAP_FAILED)return 6;
 const unsigned mx=argc==6?std::strtoul(argv[4],nullptr,10):0,my=argc==6?std::strtoul(argv[5],nullptr,10):0;
 if(mx>=v.xres||my>=v.yres)return 10;
 const auto *pixel=reinterpret_cast<volatile const uint32_t*>(memory+(v.yoffset+my)*f.line_length+(v.xoffset+mx)*4);
 int sharedFd=-1;const MagicBoxGame::Shared *shared=nullptr;
 if(argc>=4) {
  if(std::strncmp(argv[3],"/tmp/magicbox-game-",19)||!std::strstr(argv[3],"/shared"))return 7;
  sharedFd=open(argv[3],O_RDONLY|O_CLOEXEC|O_NOFOLLOW);struct stat info{};
  if(sharedFd<0||fstat(sharedFd,&info)||!S_ISREG(info.st_mode)||info.st_size!=sizeof(MagicBoxGame::Shared))return 8;
  shared=static_cast<const MagicBoxGame::Shared*>(mmap(nullptr,sizeof(MagicBoxGame::Shared),PROT_READ,MAP_SHARED,sharedFd,0));
  if(shared==MAP_FAILED||shared->magic!=MagicBoxGame::Magic||shared->version!=MagicBoxGame::Version)return 9;
 }
 const unsigned firstFrames=shared?shared->frames.load():0,firstVideo=shared?shared->videoFrames.load():0,firstPcm=shared?shared->pcmFrames.load():0,firstUnderruns=shared?shared->audioUnderruns.load():0;
 const auto lower=expected>100?expected-100:0,upper=expected+seconds*120+1000;
 std::vector<unsigned> bins(seconds);unsigned last=0,count=0,missed=0;bool initial=false;
 const uint64_t start=now(),cpuStart=cpuNow(),end=start+uint64_t(seconds)*1000000000;uint64_t wake=start;
 while(true) {
  const uint64_t t=now();if(t>=end)break;
  const uint32_t value=*pixel&0xffffffU;
  if(value&&value>=lower&&value<=upper) {
   if(!initial){last=value;initial=true;}
   else if(value>last) {
    ++count;++bins[std::min<unsigned>(seconds-1,(t-start)/1000000000)];
    if(value-last>1)missed+=value-last-1;
    last=value;
   }
  }
  wake+=2000000;timespec next{time_t(wake/1000000000),long(wake%1000000000)};
  clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&next,nullptr);
 }
 const double elapsed=(now()-start)/1e9;
 printf("{\"observed_frames\":%u,\"seconds\":%.6f,\"observed_fps\":%.6f,\"minimum_1s_fps\":%u,\"skipped_marker_sequences\":%u,\"framebuffer\":[%u,%u],\"bins\":[",count,elapsed,count/elapsed,*std::min_element(bins.begin(),bins.end()),missed,v.xres,v.yres);
 for(unsigned i=0;i<seconds;++i)printf("%s%u",i?",":"",bins[i]);
 printf("],\"observer_cpu_seconds\":%.6f,\"marker\":[%u,%u]",(cpuNow()-cpuStart)/1e9,mx,my);
 if(shared)printf(",\"emulated_fps\":%.6f,\"rendered_fps\":%.6f,\"pcm_frames_per_second\":%.6f,\"audio_underruns\":%u,\"audio_error\":%u,\"pcm_state\":%u,\"audio_peak\":%u",
  (shared->frames.load()-firstFrames)/elapsed,(shared->videoFrames.load()-firstVideo)/elapsed,
  (shared->pcmFrames.load()-firstPcm)/elapsed,shared->audioUnderruns.load()-firstUnderruns,
  shared->audioError.load(),shared->pcmState.load(),shared->audioPeak.load());
 printf("}\n");
 if(shared){munmap(const_cast<MagicBoxGame::Shared*>(shared),sizeof(*shared));close(sharedFd);}
 munmap(const_cast<uint8_t*>(memory),f.smem_len);close(fd);return 0;
}
