#ifndef MAGICBOX_ASYNC_DISPLAY_H
#define MAGICBOX_ASYNC_DISPLAY_H
#ifndef MB_ASYNC_TEST
#include "magicbox_direct_display.h"
#include "magicbox_schedule.h"
#endif
#include <algorithm>
#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
class MBAsyncDisplay {
 struct Slot{int state=0;unsigned w=0,h=0,format=0;uint32_t sequence=0;bool indexed=false;std::vector<uint8_t> pixels;uint32_t palette[256]{};};
 MBDirectDisplay display;
 Slot slots[3];unsigned readIndex=0,writeIndex=0,queued=0;
 std::mutex mutex;std::condition_variable changed;bool closing=false;std::string error;
 std::thread worker;
 void loop(){
#ifndef MB_ASYNC_TEST
  try{mbGamePinCPU(0);}catch(const std::exception &e){
   {std::lock_guard<std::mutex> lock(mutex);error=e.what();closing=true;}
   changed.notify_all();return;
  }
#endif
  while(true){
   unsigned selected;
   {
    std::unique_lock<std::mutex> lock(mutex);
    changed.wait(lock,[&]{return !error.empty()||(closing&&queued==0)||slots[readIndex].state==2;});
    if(!error.empty()||(closing&&queued==0))return;
    selected=readIndex;
    slots[selected].state=3;
   }
   auto &s=slots[selected];
   try{display.frame(s.pixels.data(),s.w,s.h,s.w*(s.indexed?1:s.format==1?4:2),s.format,s.indexed?s.palette:nullptr,s.sequence);}
   catch(const std::exception &e){
    {std::lock_guard<std::mutex> lock(mutex);error=e.what();closing=true;}
    changed.notify_all();return;
   }
   {std::lock_guard<std::mutex> lock(mutex);slots[selected].state=0;readIndex=(readIndex+1)%3;--queued;}
   changed.notify_all();
  }
 }
 public:
 MBAsyncDisplay():worker([this]{loop();}){}
 ~MBAsyncDisplay(){{std::lock_guard<std::mutex> lock(mutex);closing=true;}changed.notify_all();worker.join();}
 bool frame(const void *data,unsigned w,unsigned h,size_t pitch,unsigned format,const uint32_t *palette,uint32_t sequence){
  if(!data||!w||!h||w>512||h>512)throw std::runtime_error("Invalid async frame");
  unsigned selected;
  {
   std::unique_lock<std::mutex> lock(mutex);
   // Every accepted frame owns its slot until consumed in FIFO order.
   // A full queue blocks the producer; ready frames are never overwritten.
   changed.wait(lock,[&]{return closing||!error.empty()||slots[writeIndex].state==0;});
   if(!error.empty())throw std::runtime_error(error);
   if(closing)return false;
   selected=writeIndex;writeIndex=(writeIndex+1)%3;++queued;
   slots[selected].state=1;
  }
  auto &s=slots[selected];unsigned bytes=palette?1:format==1?4:2;
  s.w=w;s.h=h;s.format=format;s.sequence=sequence;s.indexed=palette;
  try{
   s.pixels.resize(w*h*bytes);
   for(unsigned y=0;y<h;++y)memcpy(s.pixels.data()+y*w*bytes,static_cast<const uint8_t*>(data)+y*pitch,w*bytes);
   if(palette)memcpy(s.palette,palette,256*sizeof(uint32_t));
  }catch(...){
   {std::lock_guard<std::mutex> lock(mutex);error="Async frame copy failed";closing=true;}
   changed.notify_all();throw;
  }
  {std::lock_guard<std::mutex> lock(mutex);s.state=2;}changed.notify_all();return true;
 }
 void sync(){
  std::unique_lock<std::mutex> lock(mutex);changed.wait(lock,[&]{return !error.empty()||queued==0;});
  if(!error.empty())throw std::runtime_error(error);
  lock.unlock();display.sync();
 }
};
#endif
