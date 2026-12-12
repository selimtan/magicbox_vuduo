#ifndef MAGICBOX_RESAMPLE_H
#define MAGICBOX_RESAMPLE_H
#include <cstdint>
#include <cstddef>
#include <cmath>
struct MBResampler {
 uint64_t phase=0,step=0;
 int16_t previous[2]{};
 bool havePrevious=false;
 void rate(double source,double output){step=static_cast<uint64_t>(std::llround(source/output*281474976710656.0));}
 size_t run(const int16_t *data,size_t frames,int16_t *out){
  int16_t *cursor=out;
  for(size_t i=0;i<frames;++i){
   const int16_t left=data[i*2],right=data[i*2+1];
   if(havePrevious){
    while(phase<281474976710656ULL){
     const int32_t fraction=phase>>32,remain=65536-fraction;
     *cursor++=(int32_t(previous[0])*remain+int32_t(left)*fraction)/65536;
     *cursor++=(int32_t(previous[1])*remain+int32_t(right)*fraction)/65536;
     phase+=step;
    }
    phase-=281474976710656ULL;
   }
   previous[0]=left;previous[1]=right;havePrevious=true;
  }
  return (cursor-out)/2;
 }
};
#endif
