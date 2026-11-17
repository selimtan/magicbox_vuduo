#include "present_sequence.h"
#include <cassert>
#include <cstdio>
int main(){
 mb_present_status s{};s.presented=0xfffffffeU;s.last_sequence=0xfffffffeU;
 assert(!mb_present_count_frame(&s,0,0)&&s.presented==0xfffffffeU&&s.last_sequence==0xfffffffeU);
 assert(mb_present_count_frame(&s,0xffffffffU,1)&&s.presented==0xffffffffU&&s.last_sequence==0xffffffffU);
 assert(mb_present_count_frame(&s,0,1)&&s.presented==0&&s.last_sequence==0);
 assert(!mb_present_count_frame(&s,0,0)&&s.presented==0&&s.last_sequence==0);
 assert(mb_present_count_frame(&s,1,1)&&s.presented==1&&s.last_sequence==1);
 for(unsigned n=2;n<100000;++n)assert(mb_present_count_frame(&s,n,1)&&s.presented==n&&s.last_sequence==n);
 puts("PASS real presenter accounting: control surfaces, sequence zero, wrap and 100000 frames");
}
