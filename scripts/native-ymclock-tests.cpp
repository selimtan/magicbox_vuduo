#include "magicbox_ymclock.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include <initializer_list>
static unsigned reference(double &expire,unsigned status,double base,int cycles) {
    if(expire){if((expire-(base+double(cycles)/8000000.0))>0)return status|0x80;expire=0;}
    return status;
}
int main(){
    const double inf=std::numeric_limits<double>::infinity();
    const double bases[]={0,1.0/60,1.0/3,10,3600,86400,-1,1e20,-1e20};
    const int clocks[]={0,1,32,64,128};char states[256]{};unsigned count=0;
    for(double base:bases)for(int written=0;written<133333;written+=997)for(int clock:clocks)
    for(int neighbor=-1;neighbor<=1;++neighbor)for(int cut=-2;cut<=2;++cut)for(unsigned status=0;status<4;++status){
        double expire=base+double(written)/8000000.0+double(clock)/8000000.0;
        if(neighbor)expire=std::nextafter(expire,neighbor<0?-inf:inf);
        double a=expire,b=expire;int cycle=written+clock+cut;
        auto expected=reference(a,status,base,cycle);
        auto actual=mbYMStatus(states+((count*17)%256),&b,status,base,cycle);
        assert(expected==actual&&a==b);++count;
    }
    for(double expire:{inf,-inf,std::numeric_limits<double>::quiet_NaN(),0.0,-0.0}){
        double a=expire,b=expire;assert(reference(a,3,0,17)==mbYMStatus(states,&b,3,0,17));assert(a==b);++count;
    }
    std::printf("PASS exact YM busy deadline: %u floating boundary/frame-base/cache-collision cases\n",count);
}
