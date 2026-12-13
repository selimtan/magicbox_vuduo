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
#if defined(MB_ASYNC_RGB565_TRANSFER) || defined(MB_ASYNC_SCANLINE_PACING)
#define MB_ASYNC_PACED_QUEUE
#endif
class MBAsyncDisplay {
#ifdef MB_ASYNC_RGB565_TRANSFER
 public:
 enum class Reserve { Standard, Deep, Refill };
 private:
#endif
 struct Slot{int state=0;unsigned w=0,h=0,format=0;uint32_t sequence=0;bool indexed=false,portrait=false;std::vector<uint8_t> pixels;uint32_t palette[256]{};
#ifdef MB_ASYNC_RGB565_TRANSFER
  bool owned=false;
  std::vector<uint16_t> rgb565;
#endif
 };
 MBDirectDisplay display;
#ifdef MB_ASYNC_PACED_QUEUE
 using Clock=std::chrono::steady_clock;
#ifdef MB_ASYNC_SCANLINE_PACING
 static constexpr unsigned DefaultPrefill=5, DefaultPacedCapacity=8;
#else
 static constexpr unsigned DefaultPrefill=3, DefaultPacedCapacity=4;
#endif
 const std::chrono::nanoseconds period;
 const unsigned capacity,prefill;
#ifdef MB_ASYNC_RGB565_TRANSFER
 static constexpr unsigned DeepPrefill=8, DeepPacedCapacity=10;
 static constexpr unsigned RefillPrefill=12, RefillPacedCapacity=14;
 Slot slots[RefillPacedCapacity];
#else
 Slot slots[DefaultPacedCapacity];
#endif
 unsigned readIndex=0,writeIndex=0,queued=0,epoch=0;
 bool draining=false,warming=true;
#else
 static constexpr unsigned capacity=3;
 Slot slots[capacity];unsigned readIndex=0,writeIndex=0,queued=0;
#endif
 std::mutex mutex;std::condition_variable changed;bool closing=false;std::string error;
 std::thread worker;
 void loop(){
#ifndef MB_ASYNC_TEST
  try{mbGamePinCPU(0);}catch(const std::exception &e){
   {std::lock_guard<std::mutex> lock(mutex);error=e.what();closing=true;}
   changed.notify_all();return;
  }
#endif
#ifdef MB_ASYNC_PACED_QUEUE
  Clock::time_point due{};
  unsigned seenEpoch=0;
#endif
  while(true){
   unsigned selected;
#ifdef MB_ASYNC_PACED_QUEUE
   bool flush;
#endif
   {
    std::unique_lock<std::mutex> lock(mutex);
#ifdef MB_ASYNC_PACED_QUEUE
    changed.wait(lock,[&]{return !error.empty()||(closing&&queued==0)||
     (slots[readIndex].state==2&&(!period.count()||closing||draining||!warming||queued>=prefill));});
#else
    changed.wait(lock,[&]{return !error.empty()||(closing&&queued==0)||slots[readIndex].state==2;});
#endif
    if(!error.empty()||(closing&&queued==0))return;
    selected=readIndex;
    slots[selected].state=3;
#ifdef MB_ASYNC_PACED_QUEUE
    flush=draining||closing;
    if(seenEpoch!=epoch){seenEpoch=epoch;due={};}
    if(!flush)warming=false;
#endif
   }
#ifdef MB_ASYNC_PACED_QUEUE
   if(period.count()&&!flush&&due.time_since_epoch().count()){
    const auto earliest=due-std::chrono::milliseconds(3);
    if(Clock::now()<earliest)std::this_thread::sleep_until(earliest);
   }
#endif
   auto &s=slots[selected];
   const void *pixels=s.pixels.data();
#ifdef MB_ASYNC_RGB565_TRANSFER
   if(s.owned)pixels=s.rgb565.data();
#endif
  try{display.frame(pixels,s.w,s.h,s.w*(s.indexed?1:s.format==1?4:2),s.format,s.indexed?s.palette:nullptr,s.sequence,s.portrait);}
   catch(const std::exception &e){
    {std::lock_guard<std::mutex> lock(mutex);error=e.what();closing=true;}
    changed.notify_all();return;
   }
#ifdef MB_ASYNC_PACED_QUEUE
   if(period.count()&&!flush){
    const auto now=Clock::now();
    if(!due.time_since_epoch().count()||now>due+std::chrono::seconds(1))due=now;
    due+=period;
   }
#endif
   {std::lock_guard<std::mutex> lock(mutex);slots[selected].state=0;readIndex=(readIndex+1)%capacity;--queued;}
   changed.notify_all();
  }
 }
 public:
#ifdef MB_ASYNC_PACED_QUEUE
 explicit MBAsyncDisplay(double fps=0
#ifdef MB_ASYNC_RGB565_TRANSFER
  ,Reserve reserve=Reserve::Standard
#endif
  )
#ifdef MB_ASYNC_SCANLINE_PACING
  :period(fps>0&&display.scanlines()?static_cast<int64_t>(1000000000.0/fps):0),
#else
  :period(fps>0?static_cast<int64_t>(1000000000.0/fps):0),
#endif
#ifdef MB_ASYNC_RGB565_TRANSFER
   capacity(period.count()?(reserve==Reserve::Refill?RefillPacedCapacity:
                           reserve==Reserve::Deep?DeepPacedCapacity:DefaultPacedCapacity):3),
   prefill(reserve==Reserve::Refill?RefillPrefill:reserve==Reserve::Deep?DeepPrefill:DefaultPrefill),
#else
   capacity(period.count()?DefaultPacedCapacity:3),prefill(DefaultPrefill),
#endif
   worker([this]{loop();}){}
#else
 MBAsyncDisplay():worker([this]{loop();}){}
#endif
 ~MBAsyncDisplay(){{std::lock_guard<std::mutex> lock(mutex);closing=true;}changed.notify_all();worker.join();}
 bool frame(const void *data,unsigned w,unsigned h,size_t pitch,unsigned format,const uint32_t *palette,uint32_t sequence,bool portrait=false){
  if(!data||!w||!h||w>512||h>512)throw std::runtime_error("Invalid async frame");
  unsigned selected;
  {
   std::unique_lock<std::mutex> lock(mutex);
   // Every accepted frame owns its slot until consumed in FIFO order.
   // A full queue blocks the producer; ready frames are never overwritten.
   changed.wait(lock,[&]{return closing||!error.empty()||slots[writeIndex].state==0;});
   if(!error.empty())throw std::runtime_error(error);
   if(closing)return false;
   selected=writeIndex;writeIndex=(writeIndex+1)%capacity;++queued;
   slots[selected].state=1;
  }
  auto &s=slots[selected];unsigned bytes=palette?1:format==1?4:2;
  s.w=w;s.h=h;s.format=format;s.sequence=sequence;s.indexed=palette;s.portrait=portrait;
#ifdef MB_ASYNC_RGB565_TRANSFER
  s.owned=false;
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
#ifdef MB_ASYNC_RGB565_TRANSFER
 bool takeRGB565(std::vector<uint16_t> &pixels,unsigned w,unsigned h,uint32_t sequence){
  if(!w||!h||w>512||h>512||pixels.size()!=size_t(w)*h)throw std::runtime_error("Invalid owned RGB565 frame");
  {
   std::unique_lock<std::mutex> lock(mutex);
   changed.wait(lock,[&]{return closing||!error.empty()||slots[writeIndex].state==0;});
   if(!error.empty())throw std::runtime_error(error);
   if(closing)return false;
   auto &slot=slots[writeIndex];
   slot.rgb565.swap(pixels);
   slot.w=w;slot.h=h;slot.format=2;slot.sequence=sequence;slot.indexed=false;slot.portrait=false;slot.owned=true;
   slot.state=2;writeIndex=(writeIndex+1)%capacity;++queued;
  }
  changed.notify_all();return true;
 }
#endif
 void sync(){
  std::unique_lock<std::mutex> lock(mutex);
#ifdef MB_ASYNC_PACED_QUEUE
  draining=true;changed.notify_all();
#endif
  changed.wait(lock,[&]{return !error.empty()||queued==0;});
  if(!error.empty())throw std::runtime_error(error);
#ifdef MB_ASYNC_PACED_QUEUE
  draining=false;warming=true;++epoch;
#endif
  lock.unlock();display.sync();
 }
};
#undef MB_ASYNC_PACED_QUEUE
#endif
