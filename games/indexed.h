/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MAGICBOX_GAME_INDEXED_H
#define MAGICBOX_GAME_INDEXED_H
#include "gameprotocol.h"
#include <algorithm>
#include <cstring>
#include <iterator>
namespace MagicBoxGame {
inline uint32_t expand16(uint16_t value,bool rgb565) {
    const unsigned r=rgb565?(value>>11)&31:(value>>10)&31;
    const unsigned g=rgb565?(value>>5)&63:(value>>5)&31,b=value&31;
    const unsigned green=rgb565?(g<<2)|(g>>4):(g<<3)|(g>>2);
    return 0xff000000U|((r<<3|r>>2)<<16)|(green<<8)|(b<<3|b>>2);
}
class IndexedEncoder {
    uint32_t codes[65536]{},generation=0;
    unsigned lookup(uint16_t value,Frame &frame,unsigned &colors,uint32_t stamp,bool rgb565) {
        const auto previous=codes[value];
        if((previous&0xffffff00U)==stamp)return previous&255;
        if(colors==256)return 256;
        const unsigned index=colors++;
        frame.palette[index]=expand16(value,rgb565);
        codes[value]=stamp|index;return index;
    }
public:
    bool encode(Frame &frame,const void *data,unsigned width,unsigned height,size_t pitch,bool rgb565) {
        if(!width||!height||width>Width||height>Height||pitch<width*2)return false;
        if(++generation==0x1000000U){std::fill(std::begin(codes),std::end(codes),0);generation=1;}
        const uint32_t stamp=generation<<8;unsigned colors=0;
        auto *target=reinterpret_cast<uint8_t*>(frame.pixels);
        for(unsigned y=0;y<height;++y){
            const auto *row=static_cast<const uint8_t*>(data)+y*pitch;
            unsigned x=0;
            for(;x+1<width;x+=2){
                uint16_t first,second;std::memcpy(&first,row+x*2,2);std::memcpy(&second,row+x*2+2,2);
                const unsigned a=lookup(first,frame,colors,stamp,rgb565),b=lookup(second,frame,colors,stamp,rgb565);
                if(a>255||b>255)return false;
                const uint16_t pair=a|(b<<8);std::memcpy(target+y*width+x,&pair,2);
            }
            if(x<width){uint16_t last;std::memcpy(&last,row+x*2,2);const auto index=lookup(last,frame,colors,stamp,rgb565);if(index>255)return false;target[y*width+x]=index;}
        }
        frame.format=Indexed8;frame.colors=colors;return true;
    }
};
}
#endif
