#ifndef MAGICBOX_ASYNC_DISPLAY_H
#define MAGICBOX_ASYNC_DISPLAY_H
#ifndef MB_ASYNC_TEST
#include "magicbox_direct_display.h"
#include "magicbox_schedule.h"
#endif
#include <algorithm>
#include <chrono>
#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
class MBAsyncDisplay {
 struct Slot {
  int state=0;
  unsigned w=0,h=0,format=0;
  uint32_t sequence=0;
  bool indexed=false, uploaded=false;
  const void *borrowed=nullptr;
  size_t pitch=0;
  std::chrono::steady_clock::time_point notBefore{};
  std::vector<uint8_t> pixels;
  uint32_t palette[256]{};
 };
 MBDirectDisplay display;
 using Clock=std::chrono::steady_clock;
 static constexpr unsigned reserveCapacity=2, reservePrefill=1;
 Slot slots[3];
 const std::chrono::nanoseconds period, cadence;
 Clock::time_point scheduledStart{};
 uint32_t scheduledFirst=0;
 const unsigned capacity;
 unsigned readIndex=0,writeIndex=0,queued=0,epoch=0;
 bool warming=true,draining=false;
 std::mutex mutex;std::condition_variable changed;bool closing=false;std::string error;
 std::thread worker;
 void loop(){
#ifndef MB_ASYNC_TEST
  try{mbGamePinCPU(0);}catch(const std::exception &e){
   {std::lock_guard<std::mutex> lock(mutex);error=e.what();closing=true;}
   changed.notify_all();return;
  }
#endif
  Clock::time_point nextDue{}, lastAcknowledged{};
  auto refresh = std::chrono::nanoseconds(16666667);
  unsigned seenEpoch=0;
  while(true){
   unsigned selected;
   bool flush;

   {
    std::unique_lock<std::mutex> lock(mutex);
    changed.wait(lock,[&]{
     return !error.empty()||(closing&&queued==0)||
      (slots[readIndex].state==2&&(!period.count()||closing||draining||!warming||queued>=reservePrefill));
    });
    if(!error.empty()||(closing&&queued==0))return;
    if(seenEpoch!=epoch){
     seenEpoch=epoch;
     nextDue={};
     lastAcknowledged={};
    }
    flush=closing||draining;
    if(!flush)warming=false;
    selected=readIndex;
    slots[selected].state=3;
   }
   auto &s=slots[selected];
   try {
#ifndef MB_ASYNC_TEST
    if (s.borrowed) {
     // Only the CPU0 presenter writes the shared GPU arena. Return the
     // source to the renderer as soon as the upload stops reading it.
     display.upload(s.borrowed,s.w,s.h,s.pitch,s.format,nullptr);
     {std::lock_guard<std::mutex> lock(mutex);s.uploaded=true;}
     changed.notify_all();
    } else {
     display.upload(s.pixels.data(),s.w,s.h,s.w*(s.indexed?1:s.format==1?4:2),
                    s.format,s.indexed?s.palette:nullptr);
    }
#endif
    if(period.count()&&!flush&&nextDue.time_since_epoch().count()&&
       nextDue>lastAcknowledged+refresh+refresh/2)
     std::this_thread::sleep_until(lastAcknowledged+refresh+std::chrono::milliseconds(2));
#ifndef MB_ASYNC_TEST
    if (!flush && s.notBefore > Clock::now()) std::this_thread::sleep_until(s.notBefore);
    display.show(s.w,s.h,s.format,s.indexed,s.sequence);
#else
    display.frame(s.pixels.data(),s.w,s.h,s.w*(s.indexed?1:s.format==1?4:2),s.format,
                  s.indexed?s.palette:nullptr,s.sequence);
#endif
   }
   catch(const std::exception &e){
    {std::lock_guard<std::mutex> lock(mutex);error=e.what();closing=true;}
    changed.notify_all();return;
   }
   if(period.count()&&!flush){
    const auto now=Clock::now();
    if(lastAcknowledged.time_since_epoch().count()){
     const auto interval=std::chrono::duration_cast<std::chrono::nanoseconds>(now-lastAcknowledged);
     if(interval>std::chrono::milliseconds(13)&&interval<std::chrono::milliseconds(21))
      refresh=(refresh*15+interval)/16;
    }
    if(!nextDue.time_since_epoch().count()||now>nextDue+std::chrono::seconds(1))
     nextDue=now;
    nextDue+=period;
    lastAcknowledged=now;
   }
   {std::lock_guard<std::mutex> lock(mutex);slots[selected].state=0;readIndex=(readIndex+1)%capacity;--queued;}
   changed.notify_all();
  }
 }
 public:
 explicit MBAsyncDisplay(double fps=0,bool producerPaced=false)
  :period(fps>0&&!producerPaced?static_cast<int64_t>(1000000000.0/fps):0),
   cadence(fps>0?static_cast<int64_t>(1000000000.0/fps):0),
   capacity(fps>0?reserveCapacity:3),worker([this]{loop();}){}
 void scheduleEpoch(Clock::time_point start,uint32_t first){
  std::lock_guard<std::mutex> lock(mutex);
  scheduledStart=start;
  scheduledFirst=first;
 }
 ~MBAsyncDisplay(){{std::lock_guard<std::mutex> lock(mutex);closing=true;}changed.notify_all();worker.join();}
 bool frame(const void *data,unsigned w,unsigned h,size_t pitch,unsigned format,const uint32_t *palette,uint32_t sequence){
  if(!data||!w||!h||w>512||h>512)throw std::runtime_error("Invalid async frame");
  unsigned selected;
  bool borrow;
  {
   std::unique_lock<std::mutex> lock(mutex);
   // Every accepted frame owns its slot until consumed in FIFO order.
   // A full queue blocks the producer; ready frames are never overwritten.
   changed.wait(lock,[&]{return closing||!error.empty()||slots[writeIndex].state==0;});
   if(!error.empty())throw std::runtime_error(error);
   if(closing)return false;
   selected=writeIndex;writeIndex=(writeIndex+1)%capacity;++queued;
   borrow=queued==1&&cadence.count()&&!palette;
   Slot &slot=slots[selected];
   slot.notBefore={};
   if (scheduledFirst && cadence.count()) {
    // Leave room for a ready frame without accumulating extra delay: each
    // presentation target is tied to its native control-latch time.
    const uint32_t offset=sequence-scheduledFirst;
    slot.notBefore=scheduledStart+offset*cadence+std::chrono::milliseconds(24);
   }
   slot.state=1;
  }
  auto &s=slots[selected];unsigned bytes=palette?1:format==1?4:2;
  s.w=w;s.h=h;s.format=format;s.sequence=sequence;s.indexed=palette;s.borrowed=nullptr;
#ifndef MB_ASYNC_TEST
  if (borrow) {
   std::unique_lock<std::mutex> lock(mutex);
   s.borrowed=data;s.pitch=pitch;s.uploaded=false;s.state=2;
   changed.notify_all();
   changed.wait(lock,[&]{return s.uploaded||!error.empty();});
   if(!error.empty())throw std::runtime_error(error);
   return true;
  }
#endif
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
  std::unique_lock<std::mutex> lock(mutex);
  if(queued){draining=true;changed.notify_all();}
  changed.wait(lock,[&]{return !error.empty()||queued==0;});
  if(!error.empty())throw std::runtime_error(error);
  if(period.count()&&!warming){++epoch;warming=true;}
  draining=false;
  lock.unlock();display.sync();
 }
};
#endif
