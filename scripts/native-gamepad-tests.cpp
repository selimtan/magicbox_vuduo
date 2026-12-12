/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "gamepadmapping.h"
#include <cassert>
#include <iostream>

using namespace MagicBoxPad;
Profile defaults() {
    Profile p{};
    const unsigned codes[Count]={BTN_SOUTH,BTN_WEST,BTN_SELECT,BTN_START,BTN_DPAD_UP,BTN_DPAD_DOWN,BTN_DPAD_LEFT,BTN_DPAD_RIGHT,BTN_EAST,BTN_NORTH,BTN_TL,BTN_TR,BTN_TL2,BTN_TR2,BTN_THUMBL,BTN_THUMBR};
    for(unsigned n=0;n<Count;++n)p[n]={EV_KEY,codes[n],0};
    return p;
}
void key(Device &device,unsigned code,int value) {
    device.transitions.clear();input_event event{};event.type=EV_KEY;event.code=code;event.value=value;device.apply(event);
}
int main() {
    auto now=Clock::now();auto advance=[&](int ms=20){now+=std::chrono::milliseconds(ms);return now;};
    Device pad;pad.profile=defaults();Mapping mapping;mapping.reset(pad.profile);
    key(pad,BTN_START,1);assert(mapping.update(pad,advance())==Mapping::None);
    pad.transitions.clear();assert(mapping.update(pad,advance(1990))==Mapping::None&&!mapping.mapping);
    assert(mapping.update(pad,advance(11))==Mapping::None&&mapping.mapping&&mapping.target()==X);
    key(pad,BTN_START,0);mapping.update(pad,advance());assert(mapping.step==0);
    // Swapping X/Y is allowed; an already explicitly assigned input cannot be reused.
    key(pad,BTN_NORTH,1);mapping.update(pad,advance());assert(mapping.step==0);
    key(pad,BTN_NORTH,0);mapping.update(pad,advance());assert(mapping.step==1&&mapping.draft[X].code==BTN_NORTH);
    pad.transitions.clear();mapping.update(pad,advance());
    key(pad,BTN_NORTH,1);mapping.update(pad,advance());
    key(pad,BTN_NORTH,0);mapping.update(pad,advance());assert(mapping.step==1);
    pad.transitions.clear();mapping.update(pad,advance());
    key(pad,BTN_WEST,1);mapping.update(pad,advance());
    key(pad,BTN_WEST,0);mapping.update(pad,advance());assert(mapping.step==2&&mapping.draft[Y].code==BTN_WEST);
    // Partial mapping can be saved; untouched bindings retain their previous values.
    pad.transitions.clear();mapping.update(pad,advance());
    key(pad,BTN_START,1);mapping.update(pad,advance());
    pad.transitions.clear();assert(mapping.update(pad,advance(2001))==Mapping::Save);
    assert(mapping.draft[X].code==BTN_NORTH&&mapping.draft[Y].code==BTN_WEST&&mapping.draft[A]==pad.profile[A]);
    const auto original=pad.profile;
    mapping.reset(original);pad.keys.fill(false);mapping.begin();mapping.update(pad,advance());
    key(pad,BTN_SELECT,1);mapping.update(pad,advance());pad.transitions.clear();
    assert(mapping.update(pad,advance(2001))==Mapping::Cancel&&pad.profile==original);
    // B is a short mapping candidate and a long cancel command.
    pad.keys.fill(false);mapping.reset(original);mapping.begin();mapping.update(pad,advance());
    key(pad,BTN_EAST,1);mapping.update(pad,advance());pad.transitions.clear();
    assert(mapping.update(pad,advance(2001))==Mapping::Cancel);
    // Complete all sixteen controls, including assigning Start/Back with short presses.
    pad.keys.fill(false);mapping.reset(original);mapping.begin();pad.transitions.clear();mapping.update(pad,advance());
    for(unsigned n=0;n<Count;++n) {
        assert(mapping.target()==Order[n]);const unsigned code=original[Order[n]].code;
        key(pad,code,1);mapping.update(pad,advance());
        key(pad,code,0);mapping.update(pad,advance());assert(mapping.step==n+1);
        pad.transitions.clear();mapping.update(pad,advance());
    }
    assert(mapping.draft==original&&validProfile(mapping.draft));
    key(pad,BTN_START,1);mapping.update(pad,advance());pad.transitions.clear();
    assert(mapping.update(pad,advance(2001))==Mapping::Save);
    // Optional controls can be skipped; required command bindings cannot be missing.
    mapping.reset(original);mapping.begin();mapping.skip();assert(mapping.target()==Y&&!mapping.draft[X].type);
    auto bad=original;bad[Start]={};assert(!validProfile(bad));bad=original;bad[X]=bad[Y];assert(!validProfile(bad));
    Profile decoded{};const std::string id="0003-046d-c21d-0114-0123456789abcdef";
    const auto serialized=encode(id,original);assert(decode(serialized,id,decoded)&&decoded==original);
    assert(!decode(serialized+"extra",id,decoded));assert(!decode(serialized,"different",decoded));
    assert(!decode(serialized.substr(0,serialized.size()-7),id,decoded));
    const auto directory=std::filesystem::temp_directory_path()/("magicbox-pad-test-"+std::to_string(getpid()));
    std::filesystem::create_directories(directory);
    saveProfile(directory.string(),id,original);std::ifstream input(directory/(id+".map"));
    const std::string saved{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};assert(saved==serialized);
    bool rejected=false;try{saveProfile(directory.string(),"../escape",original);}catch(const std::exception &){rejected=true;}assert(rejected);
    rejected=false;try{saveProfile(directory.string(),id,bad);}catch(const std::exception &){rejected=true;}assert(rejected);
    std::filesystem::create_directory_symlink(directory,directory/"unsafe");rejected=false;
    try{saveProfile((directory/"unsafe").string(),id,original);}catch(const std::exception &){rejected=true;}assert(rejected);
    std::filesystem::remove_all(directory);
    // Centring one direction source cannot clear another source; custom axis mapping wins.
    pad.keys.fill(false);pad.profile=original;pad.profile[Left]={EV_ABS,ABS_HAT0X,-1};
    pad.axes[ABS_HAT0X]={true,-1,1,0,-1};pad.axes[ABS_X]={true,-32768,32767,2048,0};
    assert((pad.mask()|pad.directionMask())&(1U<<Left));pad.axes[ABS_X].value=32767;
    assert(pad.directionMask()&(1U<<Right));pad.axes[ABS_X].value=0;
    assert((pad.mask()|pad.directionMask())&(1U<<Left));
    pad.profile[Left]={EV_ABS,ABS_HAT0X,1};pad.profile[Right]={EV_ABS,ABS_HAT0X,-1};
    assert(!(pad.directionMask()&(1U<<Left))&&(pad.mask()&(1U<<Right)));
    // The same F310 stick angle must stay diagonal as its smaller component
    // crosses half travel. Check all four quadrants and cardinal input.
    pad.profile=original;
    pad.axes[ABS_HAT0X].value=0;
    pad.axes[ABS_Y]={true,-32768,32767,2048,0};
    for (int x : {-1,1}) for (int y : {-1,1}) {
        const auto diagonal=(1U<<(x<0?Left:Right))|(1U<<(y<0?Up:Down));
        for (int magnitude : {14000,18000}) {
            pad.axes[ABS_X].value=x*magnitude;
            pad.axes[ABS_Y].value=y*29000;
            assert(pad.directionMask()==diagonal);
        }
    }
    pad.axes[ABS_X].value=-14000;pad.axes[ABS_Y].value=-14000;
    assert(pad.directionMask()==((1U<<Left)|(1U<<Up)));
    pad.axes[ABS_X].value=-8000;pad.axes[ABS_Y].value=-8000;
    assert(!pad.directionMask());
    pad.axes[ABS_Y].value=-30000;
    assert(pad.directionMask()==(1U<<Up));
    pad.axes[ABS_X].value=-14000;
    pad.profile[X]={EV_ABS,ABS_X,-1};
    assert(pad.directionMask()==(1U<<Up)&&!pad.active(pad.profile[X]));
    pad.axes[ABS_X].value=-18000;
    assert(pad.directionMask()==(1U<<Up)&&pad.active(pad.profile[X]));
    pad.profile=original;
    pad.profile[Left]={EV_ABS,ABS_X,-1};pad.profile[Up]={EV_ABS,ABS_Y,-1};
    pad.axes[ABS_X].value=-14000;pad.axes[ABS_Y].value=-29000;
    assert(pad.mask()==((1U<<Left)|(1U<<Up)));
    pad.profile=original;
    pad.axes[ABS_X].value=0;pad.axes[ABS_Y].value=0;
    pad.axes[ABS_HAT0X].value=-1;pad.axes[ABS_HAT0Y]={true,-1,1,0,-1};
    assert(pad.directionMask()==((1U<<Left)|(1U<<Up)));
    pad.axes[ABS_HAT0X].value=0;
    assert(pad.directionMask()==(1U<<Up));
    pad.axes[ABS_Z]={true,0,255,0,0};assert(!pad.axes[ABS_Z].pressed(ABS_Z,-1)&&!pad.axes[ABS_Z].pressed(ABS_Z,1));
    pad.axes[ABS_Z].value=200;assert(pad.axes[ABS_Z].pressed(ABS_Z,1));
    // Key autorepeat must not produce another mapping step.
    key(pad,BTN_WEST,1);key(pad,BTN_WEST,2);assert(pad.transitions.empty()&&pad.keys[BTN_WEST]);
    Hub hub("/nonexistent","/nonexistent");hub.poll();assert(hub.count()==0&&hub.mask(0)==0);hub.close();
    std::cout<<"PASS gamepad mapping gestures, full sequence, swap/duplicate, atomic persistence, axes and independent direction sources\n";
}
