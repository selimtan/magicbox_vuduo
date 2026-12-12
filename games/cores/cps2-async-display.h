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
 using Clock=std::chrono::steady_clock;
 static constexpr unsigned LargestQueue=24;
 struct Slot{int state=0;unsigned w=0,h=0,format=0;uint32_t sequence=0;bool indexed=false;std::vector<uint8_t> pixels;uint32_t palette[256]{};};
 MBDirectDisplay display;
 const std::chrono::nanoseconds scanlinePeriod, reservePeriod;
 Slot *drawing=nullptr;
 Slot slots[LargestQueue];const unsigned capacity;unsigned readIndex=0,writeIndex=0,queued=0;
 const bool portrait,cpu1Input,uploadAhead;
 std::vector<uint8_t> portraitPixels;
 unsigned portraitWidth=0,portraitHeight=0,portraitBytes=0;
 std::mutex mutex;std::condition_variable changed;bool closing=false,draining=false,warming=true;std::string error;
 unsigned epoch=0,emptyAfterPresent=0;
 std::thread worker;
 template<unsigned Bytes>
 void rotatePortrait(const Slot &slot,unsigned width){
  constexpr unsigned tile=16;
  const unsigned left=(width-slot.h)/2;
  const size_t pitch=width*Bytes;
#if defined(MAGICBOX_CPS1_PACKED_PORTRAIT) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  if constexpr (Bytes == 1 || Bytes == 2) {
   constexpr unsigned pixelsPerWord = 4 / Bytes;
   if (!((slot.w | slot.h | width | left) & (pixelsPerWord - 1))) {
    // Pack vertically adjacent source pixels in one contiguous output word.
    for (unsigned x = 0; x < slot.w; x += tile) {
     const unsigned columns = std::min(tile, slot.w - x);
     for (unsigned y = 0; y < slot.h; y += tile) {
      const unsigned end = std::min(y + tile, slot.h);
      for (unsigned row = y; row < end; row += pixelsPerWord) {
       const unsigned sourceStride = slot.w * Bytes;
       const auto *first = slot.pixels.data() + row * sourceStride + x * Bytes;
       const auto *second = first + sourceStride;
       auto *out = portraitPixels.data() + (slot.w - 1 - x) * pitch + (left + row) * Bytes;
       for (unsigned column = 0; column < columns; ++column) {
        uint32_t value;
        if constexpr (Bytes == 1) {
         const auto *third = second + sourceStride;
         const auto *fourth = third + sourceStride;
         value = uint32_t(first[column]) | (uint32_t(second[column]) << 8) |
                 (uint32_t(third[column]) << 16) | (uint32_t(fourth[column]) << 24);
        } else {
         uint16_t top, bottom;
         memcpy(&top, __builtin_assume_aligned(first + column * 2, 2), sizeof(top));
         memcpy(&bottom, __builtin_assume_aligned(second + column * 2, 2), sizeof(bottom));
         value = uint32_t(top) | (uint32_t(bottom) << 16);
        }
        auto *word = __builtin_assume_aligned(out - column * pitch, 4);
        memcpy(word, &value, sizeof(value));
       }
      }
     }
    }
    return;
   }
  }
#endif
  // Keep neighboring source rows and destination columns in cache together.
  for(unsigned x=0;x<slot.w;x+=tile){
   const unsigned columns=std::min(tile,slot.w-x);
   for(unsigned y=0;y<slot.h;y+=tile){
    const unsigned end=std::min(y+tile,slot.h);
    for(unsigned row=y;row<end;++row){
     const auto *source=slot.pixels.data()+(row*slot.w+x)*Bytes;
     auto *dest=portraitPixels.data()+(slot.w-x-columns)*pitch+(left+row)*Bytes;
     for(unsigned column=0;column<columns;++column)
      memcpy(dest+(columns-1-column)*pitch,source+column*Bytes,Bytes);
    }
   }
  }
 }
 void present(const Slot &slot){
  const unsigned bytes=slot.indexed?1:slot.format==1?4:2;
  const auto *palette=slot.indexed?slot.palette:nullptr;
  if(!portrait){
   display.frame(slot.pixels.data(),slot.w,slot.h,slot.w*bytes,slot.format,palette,slot.sequence,false,cpu1Input,uploadAhead);
   return;
  }
  const bool hardwareViewport=display.portraitViewport();
  // With an older presenter, keep 9/16 of the 4:3 canvas for the game.
  const unsigned width=hardwareViewport?slot.h:(slot.h*16+8)/9,height=slot.w;
  if(width>512)throw std::runtime_error("Portrait frame exceeds the native canvas");
  if(portraitWidth!=width||portraitHeight!=height||portraitBytes!=bytes){
   if(!portraitWidth&&hardwareViewport)fprintf(stderr,"CPS2_PORTRAIT_GPU_VIEWPORT\n");
   portraitPixels.assign(width*height*bytes,0);
   portraitWidth=width;portraitHeight=height;portraitBytes=bytes;
  }
  if(bytes==2)rotatePortrait<2>(slot,width);
  else if(bytes==4)rotatePortrait<4>(slot,width);
  else rotatePortrait<1>(slot,width);
  display.frame(portraitPixels.data(),width,height,width*bytes,slot.format,palette,slot.sequence,hardwareViewport,cpu1Input);
 }
 void loop(){
#ifndef MB_ASYNC_TEST
  try{mbGamePinCPU(cpu1Input?1:0);}catch(const std::exception &e){
   {std::lock_guard<std::mutex> lock(mutex);error=e.what();closing=true;}
   changed.notify_all();return;
  }
#endif
  Clock::time_point due{};
  unsigned seenEpoch=0;
  bool refilling=false;
  while(true){
   unsigned selected;
   bool paced;
   auto period=scanlinePeriod;
   {
    std::unique_lock<std::mutex> lock(mutex);
    changed.wait(lock,[&]{return !error.empty()||(closing&&queued==0)||
     (slots[readIndex].state==2&&(!scanlinePeriod.count()||closing||draining||!warming||queued>=capacity-2));});
    if(!error.empty()||(closing&&queued==0))return;
    selected=readIndex;
    slots[selected].state=3;
    paced=scanlinePeriod.count()&&!closing&&!draining;
    if(seenEpoch!=epoch){seenEpoch=epoch;due={};refilling=false;}
    if(paced){
     warming=false;
     if(reservePeriod.count()){
      // Keep the FIFO buffered during sustained bursts of render work.
      if(queued<=capacity/2)refilling=true;
      else if(queued>=capacity-3)refilling=false;
      if(refilling)period=reservePeriod;
     }
    }
   }
   const bool softwarePacing=paced&&(!reservePeriod.count()||refilling);
   // Filled queues submit immediately and let the hardware VSync set the cadence.
   if(!softwarePacing)due={};
   if(softwarePacing&&due.time_since_epoch().count()){
    const auto earliest=due-std::chrono::milliseconds(reservePeriod.count()?8:3);
    if(Clock::now()<earliest)std::this_thread::sleep_until(earliest);
   }
   auto &s=slots[selected];
   try{present(s);}
   catch(const std::exception &e){
    {std::lock_guard<std::mutex> lock(mutex);error=e.what();closing=true;}
    changed.notify_all();return;
   }
   if(softwarePacing){
    const auto now=Clock::now();
    if(!due.time_since_epoch().count()||now>due+std::chrono::seconds(1))due=now;
    due+=period;
   }
   {
    std::lock_guard<std::mutex> lock(mutex);
    slots[selected].state=0;readIndex=(readIndex+1)%capacity;--queued;
    if(paced&&!draining&&slots[readIndex].state!=2)++emptyAfterPresent;
   }
   changed.notify_all();
  }
 }
 void cancelDraw() noexcept {
  if(!drawing)return;
  {
   std::lock_guard<std::mutex> lock(mutex);
   drawing->state=0;
   drawing=nullptr;
   writeIndex=(writeIndex+capacity-1)%capacity;
   --queued;
  }
  changed.notify_all();
 }
 Slot *reserve(unsigned w,unsigned h,unsigned format,bool indexed,uint32_t sequence){
  if(!w||!h||w>512||h>512||drawing)throw std::runtime_error("Invalid async frame reservation");
  {
   std::unique_lock<std::mutex> lock(mutex);
   // The producer owns one slot. Published slots stay immutable until the
   // worker gets their hardware acknowledgement and returns them to FIFO.
   changed.wait(lock,[&]{return closing||!error.empty()||slots[writeIndex].state==0;});
   if(!error.empty())throw std::runtime_error(error);
   if(closing)return nullptr;
   drawing=&slots[writeIndex];
   writeIndex=(writeIndex+1)%capacity;
   ++queued;
   drawing->state=1;
  }
  drawing->w=w;
  drawing->h=h;
  drawing->format=format;
  drawing->indexed=indexed;
  drawing->sequence=sequence;
  try{
   drawing->pixels.resize(w*h*(indexed?1:format==1?4:2));
  }catch(...){
   cancelDraw();
   throw;
  }
  return drawing;
 }
 void publish(){
  {
   std::lock_guard<std::mutex> lock(mutex);
   drawing->state=2;
   drawing=nullptr;
  }
  changed.notify_all();
 }
 public:
 explicit MBAsyncDisplay(unsigned queueCapacity=3,bool portraitMode=false,double scanlineFps=0,bool preferCpu1=false,bool largerReserve=false,double reserveFps=0)
  :scanlinePeriod(scanlineFps>0&&display.scanlines()?static_cast<int64_t>(1000000000.0/scanlineFps):0),
   reservePeriod(reserveFps>0&&scanlinePeriod.count()?static_cast<int64_t>(1000000000.0/reserveFps):0),
   capacity(scanlinePeriod.count()?(largerReserve?LargestQueue:16):queueCapacity),portrait(portraitMode),
   cpu1Input(preferCpu1&&scanlinePeriod.count()&&display.cpu1Input()),
   uploadAhead(largerReserve&&cpu1Input&&!portrait&&display.uploadAhead()),worker([this]{loop();}){
  if(uploadAhead)fprintf(stderr,"CPS1_SCANLINES_UPLOAD_AHEAD\n");
 }
 bool usesCpu1Input() const { return cpu1Input; }
 bool scanlinePacing() const { return scanlinePeriod.count()!=0; }
 ~MBAsyncDisplay(){
  cancelDraw();
  {std::lock_guard<std::mutex> lock(mutex);closing=true;}
  changed.notify_all();
  worker.join();
 }
 uint8_t *directRGB565(unsigned w,unsigned h,uint32_t sequence){
  auto *slot=reserve(w,h,2,false,sequence);
  if(!slot)throw std::runtime_error("Native frame queue stopped");
  return slot->pixels.data();
 }
 bool publishDirectRGB565(const void *data,unsigned w,unsigned h,size_t pitch,uint32_t sequence){
  if(!drawing)return false;
  if(data!=drawing->pixels.data()||pitch!=w*2||drawing->w!=w||drawing->h!=h||drawing->sequence!=sequence)
   throw std::runtime_error("Core used a different frame than its reserved surface");
  publish();
  return true;
 }
 bool frame(const void *data,unsigned w,unsigned h,size_t pitch,unsigned format,const uint32_t *palette,uint32_t sequence){
  if(!data)throw std::runtime_error("Invalid async frame");
  auto *slot=reserve(w,h,format,palette!=nullptr,sequence);
  if(!slot)return false;
  const unsigned bytes=palette?1:format==1?4:2;
  for(unsigned y=0;y<h;++y)memcpy(slot->pixels.data()+y*w*bytes,static_cast<const uint8_t*>(data)+y*pitch,w*bytes);
  if(palette)memcpy(slot->palette,palette,256*sizeof(uint32_t));
  publish();
  return true;
 }
 void sync(){
  std::unique_lock<std::mutex> lock(mutex);
  if(scanlinePacing()){draining=true;changed.notify_all();}
  changed.wait(lock,[&]{return !error.empty()||queued==0;});
  if(!error.empty())throw std::runtime_error(error);
  if(scanlinePacing()){
   if(!warming)fprintf(stderr,"CPS2_SCANLINE_FIFO empty_after_present=%u\n",emptyAfterPresent);
   draining=false;warming=true;++epoch;
  }
  lock.unlock();display.sync();
 }
};
#endif
