#include <vector>
#include <cstring>
#include <stdexcept>
#include <atomic>
#include <chrono>
#include <thread>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <mutex>
#include <condition_variable>
static std::vector<uint32_t> seen;
static std::atomic<bool> hold{false}, entered{false};
static unsigned failAt=0;
static bool scanlinesEnabled=false;
class MBDirectDisplay {
public:
 bool scanlines() const { return scanlinesEnabled; }
 void frame(const void *p,unsigned w,unsigned h,size_t pitch,unsigned format,const uint32_t *pal,uint32_t seq,bool = false) {
  entered=true;
  while(hold)std::this_thread::sleep_for(std::chrono::microseconds(100));
  if(failAt&&seq==failAt)throw std::runtime_error("Injected presenter failure");
  std::this_thread::yield();
  auto *b=static_cast<const uint8_t*>(p);
  unsigned bytes=pal?1:format==1?4:2;
  for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w*bytes;++x)assert(b[y*pitch+x]==uint8_t(seq));
  if(pal)for(unsigned i=0;i<256;++i)assert(pal[i]==seq+i);
  seen.push_back(seq);
 }
 void sync() {}
};
#define MB_ASYNC_TEST
#define MB_ASYNC_SCANLINE_PACING
#include "magicbox_async_display.h"
static bool send(MBAsyncDisplay &d,unsigned seq) {
 unsigned format=seq%3,bytes=format==1?4:2;bool indexed=seq%4==0;if(indexed)bytes=1;
 unsigned w=17+seq%7,h=9+seq%5,pitch=w*bytes+7;
 std::vector<uint8_t> input(pitch*h,uint8_t(seq));uint32_t pal[256];
 for(unsigned i=0;i<256;++i)pal[i]=seq+i;
 bool accepted=d.frame(input.data(),w,h,pitch,format,indexed?pal:nullptr,seq);
 std::fill(input.begin(),input.end(),0);
 return accepted;
}
int main() {
 fprintf(stderr,"FIFO_TEST_PHASE order/copy/drain\n");
 for(unsigned round=0;round<10;++round){
  seen.clear();
  {
   MBAsyncDisplay d;
   for(unsigned seq=1;seq<=1000;++seq)assert(send(d,seq));
   if(round&1)d.sync(); // Other rounds must drain on destruction.
  }
  assert(seen.size()==1000);
  for(unsigned i=0;i<1000;++i)assert(seen[i]==i+1);
 }
 fprintf(stderr,"FIFO_TEST_PHASE backpressure\n");
 seen.clear();hold=true;entered=false;
 {
  MBAsyncDisplay d(60);std::atomic<unsigned> accepted{0};
  std::thread producer([&]{for(unsigned i=1;i<=20;++i){assert(send(d,i));++accepted;}});
  while(!entered)std::this_thread::yield();
  while(accepted<3)std::this_thread::yield();
  std::this_thread::sleep_for(std::chrono::milliseconds(15));
  assert(accepted==3); // The fourth frame must wait, not replace a ready frame.
  hold=false;producer.join();d.sync();
 }
 assert(seen.size()==20);for(unsigned i=0;i<20;++i)assert(seen[i]==i+1);
 fprintf(stderr,"FIFO_TEST_PHASE failure\n");
 seen.clear();failAt=3;
 {
  MBAsyncDisplay d;bool failed=false;
  try{for(unsigned i=1;i<=20;++i)send(d,i);d.sync();}
  catch(const std::runtime_error &e){failed=std::string(e.what())=="Injected presenter failure";}
  assert(failed);
 }
 assert(seen.size()==2&&seen[0]==1&&seen[1]==2);
 failAt=0;
 fprintf(stderr,"FIFO_TEST_PHASE wrap\n");
 // FIFO order follows submission, including source sequence wraparound.
 seen.clear();
 {
  MBAsyncDisplay d;send(d,0xfffffffe);send(d,0xffffffff);send(d,0);send(d,1);d.sync();
 }
 assert((seen==std::vector<uint32_t>{0xfffffffe,0xffffffff,0,1}));
 fprintf(stderr,"FIFO_TEST_PHASE scanlines prefill and drain\n");
 seen.clear();hold=true;entered=false;scanlinesEnabled=true;
 {
  MBAsyncDisplay d(60);
  for(unsigned seq=1;seq<=4;++seq)assert(send(d,seq));
  assert(!entered);
  assert(send(d,5));
  while(!entered)std::this_thread::yield();
  for(unsigned seq=6;seq<=8;++seq)assert(send(d,seq));
  hold=false;d.sync();
  assert((seen==std::vector<uint32_t>{1,2,3,4,5,6,7,8}));
  // A pause or exit must also drain a partially filled queue.
  assert(send(d,9));
  d.sync();
 }
 assert(seen.size()==9&&seen.back()==9);
 printf("PASS 10000 FIFO frames, copies, backpressure, shutdown drain, error propagation, sequence wrap\n");
}
