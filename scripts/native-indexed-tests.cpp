/* Exercise the actual lossless encoder, including overflow and palette reuse. */
#include "indexed.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <memory>
#include <vector>
using namespace MagicBoxGame;
int main(){
    auto encoder=std::make_unique<IndexedEncoder>();auto frame=std::make_unique<Frame>();
    unsigned checked=0;
    for(bool rgb565:{false,true})for(unsigned width:{1U,7U,31U,384U})for(unsigned colors:{1U,2U,16U,136U,255U,256U,257U}){
        const unsigned height=31,pitch=width*2+6;
        std::vector<uint8_t> input(pitch*height+8,0xa5);
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
            uint16_t p=((x+y*width)%colors)*79;std::memcpy(input.data()+y*pitch+x*2,&p,2);
        }
        bool result=encoder->encode(*frame,input.data(),width,height,pitch,rgb565);
        const unsigned unique=std::min(colors,width*height);
        assert(result==(unique<=256));
        if(!result)continue;
        assert(frame->format==Indexed8&&frame->colors==unique);
        const auto *indices=reinterpret_cast<const uint8_t*>(frame->pixels);
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){uint16_t value;
            std::memcpy(&value,input.data()+y*pitch+x*2,2);
            assert(indices[y*width+x]<frame->colors);
            assert(frame->palette[indices[y*width+x]]==expand16(value,rgb565));++checked;
        }
    }
    // Every 16-bit code must survive repeated palette generations exactly.
    std::array<uint16_t,256> values{};
    for(unsigned first=0;first<65536;first+=256){
        for(unsigned i=0;i<256;++i)values[i]=first+i;
        assert(encoder->encode(*frame,values.data(),256,1,512,true));
        const auto *indices=reinterpret_cast<const uint8_t*>(frame->pixels);
        for(unsigned i=0;i<256;++i){assert(frame->palette[indices[i]]==expand16(values[i],true));++checked;}
    }
    assert(!encoder->encode(*frame,values.data(),0,1,512,true));
    assert(!encoder->encode(*frame,values.data(),513,1,1026,true));
    assert(!encoder->encode(*frame,values.data(),256,1,510,true));
    std::printf("PASS %u pixels: original colors, odd widths/padded rows, 256/257-color boundary, repeated palettes, all RGB565 codes\n",checked);
}
