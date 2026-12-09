/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MAGICBOX_GAMEPAD_DETECT_H
#define MAGICBOX_GAMEPAD_DETECT_H
#include <array>
#include <cstddef>
#include <linux/input.h>
#include <sys/ioctl.h>
namespace MagicBoxPad {
template<size_t N> inline bool bit(const std::array<unsigned long,N> &bits,unsigned n) {
    return n/(8*sizeof(unsigned long))<N && (bits[n/(8*sizeof(unsigned long))]&(1UL<<(n%(8*sizeof(unsigned long)))));
}
constexpr size_t KeyWords=(KEY_MAX+8*sizeof(unsigned long))/(8*sizeof(unsigned long));
inline bool isGamepad(int fd) {
    std::array<unsigned long,KeyWords> keys{};
    std::array<unsigned long,(ABS_MAX+8*sizeof(unsigned long))/(8*sizeof(unsigned long))> axes{};
    if(ioctl(fd,EVIOCGBIT(EV_KEY,sizeof(keys)),keys.data())<0 || ioctl(fd,EVIOCGBIT(EV_ABS,sizeof(axes)),axes.data())<0)return false;
    bool buttons=false;
    for(unsigned code=BTN_JOYSTICK;code<BTN_DIGI;++code)buttons|=bit(keys,code);
    return buttons && ((bit(axes,ABS_X)&&bit(axes,ABS_Y)) || (bit(axes,ABS_HAT0X)&&bit(axes,ABS_HAT0Y)) || bit(keys,BTN_DPAD_UP));
}
}
#endif
