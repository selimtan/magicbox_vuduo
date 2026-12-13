/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MAGICBOX_GAMEPAD_H
#define MAGICBOX_GAMEPAD_H
#include "gamepaddetect.h"
#include "presentprotocol.h"
// Shared by the native settings screen and all three native game hosts.
// Button numbers are the libretro joypad ABI; labels use the Xbox/F310 layout.
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fcntl.h>
#include <fstream>
#include <linux/input.h>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace MagicBoxPad {
using Clock = std::chrono::steady_clock;
constexpr unsigned Count = 16, Players = 2;
constexpr unsigned X = 1, Y = 9, A = 0, B = 8, Back = 2, Start = 3;
constexpr unsigned Up = 4, Down = 5, Left = 6, Right = 7;
constexpr std::array<unsigned, Count> Order{{X,Y,A,B,10,11,12,13,14,15,Up,Down,Left,Right,Back,Start}};
inline const char *label(unsigned bit) {
    constexpr const char *names[Count] = {"A","X","Back","Start","Yukarı","Aşağı","Sol","Sağ","B","Y","LB","RB","LT","RT","L3","R3"};
    return bit < Count ? names[bit] : "";
}
struct Binding {
    unsigned type = 0, code = 0;
    int direction = 0;
    bool operator==(const Binding &b) const { return type==b.type && code==b.code && direction==b.direction; }
    bool operator!=(const Binding &b) const { return !(*this==b); }
    bool valid() const {
        return (!type && !code && !direction) ||
            (type==EV_KEY && code>=BTN_MISC && code<=KEY_MAX && direction==0) ||
            (type==EV_ABS && code<=ABS_MAX && (direction==-1 || direction==1));
    }
};
using Profile = std::array<Binding, Count>;
inline std::string bindingText(const Binding &b) {
    if (!b.type) return "Atanmamış";
    return std::string(b.type==EV_KEY?"Tuş ":"Eksen ")+std::to_string(b.code)+
        (b.type==EV_ABS?(b.direction<0?" −":" +"):"");
}
inline bool validProfile(const Profile &p) {
    for (unsigned n=0;n<Count;++n) {
        if (!p[n].valid()) return false;
        for (unsigned m=0;m<n;++m) if(p[n].type && p[n]==p[m]) return false;
    }
    return p[Start].type && p[Back].type;
}
inline std::string encode(const std::string &id,const Profile &profile) {
    if(!validProfile(profile)) throw std::runtime_error("Start / Back eşlemesi eksik veya tuşlar çakışıyor.");
    std::ostringstream out;out<<"MBPAD 1 "<<id<<'\n';
    for(const auto &b:profile)out<<b.type<<' '<<b.code<<' '<<b.direction<<'\n';
    return out.str();
}
inline bool decode(const std::string &data,const std::string &id,Profile &profile) {
    if(data.size()>4096)return false;
    std::istringstream input(data);std::string magic,identity,extra;unsigned version=0;Profile candidate{};
    if(!(input>>magic>>version>>identity)||magic!="MBPAD"||version!=1||identity!=id)return false;
    for(auto &b:candidate)if(!(input>>b.type>>b.code>>b.direction))return false;
    if(input>>extra || !validProfile(candidate))return false;
    profile=candidate;return true;
}
inline std::string profileRoot() { return "/etc/enigma2/magicbox-games/gamepads"; }
inline void saveProfile(const std::string &root,const std::string &id,const Profile &profile) {
    if(id.empty()||id.size()>80||id.find_first_not_of("0123456789abcdef-")!=std::string::npos)
        throw std::runtime_error("Gamepad kimliği geçersiz.");
    const auto data=encode(id,profile);
    std::error_code error;
    for(auto p=std::filesystem::path(root);!p.empty()&&p!=p.root_path();p=p.parent_path())
        if(std::filesystem::is_symlink(std::filesystem::symlink_status(p,error)))
            throw std::runtime_error("Gamepad ayar yolu güvenli değil.");
    error.clear();std::filesystem::create_directories(root,error);
    if(error)throw std::runtime_error("Gamepad ayar klasörü oluşturulamadı.");
    const auto path=root+"/"+id+".map";std::string temporary=path+".new-XXXXXX";
    const int fd=mkstemp(&temporary[0]);
    if(fd<0)throw std::runtime_error("Gamepad ayar dosyası açılamadı.");
    fcntl(fd,F_SETFD,FD_CLOEXEC);size_t done=0;
    while(done<data.size()) {
        const auto count=write(fd,data.data()+done,data.size()-done);
        if(count<0&&errno==EINTR)continue;
        if(count<=0)break;
        done+=count;
    }
    const bool synced=done==data.size() && !fsync(fd);
    const bool closed=!close(fd);
    if(!synced||!closed||rename(temporary.c_str(),path.c_str())) {
        unlink(temporary.c_str());throw std::runtime_error("Gamepad ayarları kaydedilemedi; eski eşleme korundu.");
    }
    const int directory=open(root.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if(directory>=0){const auto ignored=fsync(directory);(void)ignored;close(directory);}
}
struct Axis {
    bool present=false;
    int minimum=0,maximum=0,flat=0,value=0;
    static constexpr int StickScale = 1024;
    int stickPosition() const {
        if (!present || minimum >= maximum) return 0;
        const int64_t center = (int64_t(minimum) + maximum) / 2;
        const int64_t offset = std::clamp(value, minimum, maximum) - center;
        if (std::abs(offset) <= std::max(flat,0)) return 0;
        const int64_t travel = offset < 0 ? center - minimum : maximum - center;
        return offset * StickScale / travel;
    }
    int direction() const {
        if(!present||minimum>=maximum)return 0;
        const int64_t span=int64_t(maximum)-minimum;
        const int64_t center=(int64_t(minimum)+maximum)/2;
        const int64_t dead=std::max<int64_t>(flat,span/4);
        return value<center-dead?-1:value>center+dead?1:0;
    }
    bool pressed(unsigned code,int sign) const {
        if(!present||minimum>=maximum)return false;
        // Triggers rest at their minimum, not at the centre of their range.
        if(code==ABS_Z||code==ABS_RZ||code==ABS_GAS||code==ABS_BRAKE)
            return sign>0 && int64_t(value)>int64_t(minimum)+(int64_t(maximum)-minimum)/4;
        return direction()==sign;
    }
};
struct Transition { Binding binding;bool pressed; };
class Device {
public:
    int fd=-1;std::string path,name,id,profileError;
    Profile profile{};
    std::array<bool,KEY_MAX+1> keys{};
    std::array<Axis,ABS_MAX+1> axes{};
    std::vector<Transition> transitions;
    std::array<uint64_t,Count> pressTimes{};
    uint64_t eventCount=0;
    bool synchronized=true;
    Device()=default;Device(const Device &)=delete;Device& operator=(const Device &)=delete;
    ~Device(){if(fd>=0)close(fd);}
    bool active(const Binding &b) const {
        return b.type==EV_KEY ? b.code<keys.size()&&keys[b.code] :
            b.type==EV_ABS&&b.code<axes.size()&&axes[b.code].pressed(b.code,b.direction);
    }
    std::vector<Binding> activeBindings() const {
        std::vector<Binding> out;
        for(unsigned code=BTN_MISC;code<keys.size();++code)if(keys[code])out.push_back({EV_KEY,code,0});
        for(unsigned code=0;code<axes.size();++code)for(int sign:{-1,1})if(axes[code].pressed(code,sign))out.push_back({EV_ABS,code,sign});
        return out;
    }
    std::array<int,2> stickDirections() const {
        if (!axes[ABS_X].present || !axes[ABS_Y].present)
            return {axes[ABS_X].direction(), axes[ABS_Y].direction()};

        // Use half travel as a radial dead zone and ~22.5 degrees for the
        // sector boundaries, including when the stick was mapped explicitly.
        constexpr int dead = Axis::StickScale / 2;
        const int x = axes[ABS_X].stickPosition(), y = axes[ABS_Y].stickPosition();
        if (x * x + y * y <= dead * dead) return {};
        const int horizontal = std::abs(x), vertical = std::abs(y);
        return {horizontal * 12 >= vertical * 5 ? (x < 0 ? -1 : 1) : 0,
                vertical * 12 >= horizontal * 5 ? (y < 0 ? -1 : 1) : 0};
    }
    uint32_t mask() const {
        const auto stick = stickDirections();
        uint32_t out = directionMask(stick);
        for (unsigned n = 0; n < Count; ++n) {
            const auto &binding = profile[n];
            const bool stickDirection = n >= Up && n <= Right && binding.type == EV_ABS &&
                                        (binding.code == ABS_X || binding.code == ABS_Y);
            if (stickDirection ? stick[binding.code == ABS_Y] == binding.direction : active(binding))
                out |= 1U << n;
        }
        return out;
    }
    uint32_t directionMask() const { return directionMask(stickDirections()); }
    uint32_t directionMask(const std::array<int,2> &stick) const {
        uint32_t out=0;
        // Independent sources are ORed: centring the stick cannot release a held D-pad.
        const auto unassigned=[&](unsigned code,int sign){
            const Binding b{EV_ABS,code,sign};
            return std::none_of(profile.begin(),profile.end(),[&](const Binding &entry){return entry==b;});
        };
        const auto addAxis = [&](unsigned code, unsigned negative, unsigned positive) {
            if (unassigned(code,-1) && axes[code].pressed(code,-1)) out |= 1U << negative;
            if (unassigned(code,1) && axes[code].pressed(code,1)) out |= 1U << positive;
        };
        addAxis(ABS_HAT0X, Left, Right);
        addAxis(ABS_HAT0Y, Up, Down);

        if (stick[0] && unassigned(ABS_X,stick[0])) out |= 1U << (stick[0] < 0 ? Left : Right);
        if (stick[1] && unassigned(ABS_Y,stick[1])) out |= 1U << (stick[1] < 0 ? Up : Down);
        return out;
    }
    bool resync() {
        std::array<unsigned long,KeyWords> bits{};
        if(ioctl(fd,EVIOCGKEY(sizeof(bits)),bits.data())<0)return false;
        for(unsigned n=0;n<keys.size();++n)keys[n]=bit(bits,n);
        for(unsigned code=0;code<axes.size();++code)if(axes[code].present) {
            input_absinfo info{};if(ioctl(fd,EVIOCGABS(code),&info))return false;
            axes[code].value=info.value;
        }
        transitions.clear();return true;
    }
    void apply(const input_event &event) {
        if(event.type==EV_KEY && event.code<keys.size() && event.value!=2) {
            const bool down=event.value!=0;
            if(keys[event.code]!=down && event.code>=BTN_MISC)transitions.push_back({{EV_KEY,event.code,0},down});
            keys[event.code]=down;
        } else if(event.type==EV_ABS && event.code<axes.size()&&axes[event.code].present) {
            auto &axis=axes[event.code];bool old[2]={axis.pressed(event.code,-1),axis.pressed(event.code,1)};
            axis.value=event.value;
            for(int sign:{-1,1})if(old[sign>0]!=axis.pressed(event.code,sign))
                transitions.push_back({{EV_ABS,event.code,sign},axis.pressed(event.code,sign)});
        }
    }
    bool poll(bool measure=false) {
        transitions.clear();input_event event{};unsigned count=0;
        if (measure) {
            pressTimes.fill(0);
            if (!latencyClockChecked) {
                const int clock = CLOCK_MONOTONIC;
                latencyClock = ioctl(fd,EVIOCSCLOCKID,&clock)==0;
                latencyClockChecked = true;
            }
        }
        measure = measure && latencyClock;
        auto previousMask = measure ? mask() : 0;
        while(++count<=512) {
            const auto bytes=read(fd,&event,sizeof(event));
            if(bytes<0&&errno==EINTR)continue;
            if(bytes<0&&errno==EAGAIN)return true;
            if(bytes!=sizeof(event))return false;
            ++eventCount;
            if(event.type==EV_SYN&&event.code==SYN_DROPPED){
                synchronized=false;transitions.clear();
                if(measure)pressTimes.fill(0);
                continue;
            }
            if(!synchronized) {
                if(event.type==EV_SYN&&event.code==SYN_REPORT){
                    if(!resync())return false;
                    synchronized=true;
                    if(measure)previousMask=mask();
                }
                continue;
            }
            if(measure&&event.type==EV_SYN&&event.code==SYN_REPORT){
                const auto current=mask();
                const auto changed=current^previousMask;
                const auto ns=uint64_t(event.time.tv_sec)*1000000000+uint64_t(event.time.tv_usec)*1000;
                for(unsigned bit=0;bit<Count;++bit)
                    if(changed&(1U<<bit))pressTimes[bit]=current&(1U<<bit)?ns:0;
                previousMask=current;
            }
            apply(event);
        }
        return true;
    }
    bool open(const std::string &file,const std::string &root) {
        fd=::open(file.c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
        struct stat info{};input_id identity{};char title[128]{};
        if(fd<0||fstat(fd,&info)||!S_ISCHR(info.st_mode)||!isGamepad(fd)||ioctl(fd,EVIOCGID,&identity)||ioctl(fd,EVIOCGRAB,1))return false;
        path=file;ioctl(fd,EVIOCGNAME(sizeof(title)-1),title);name=title;
        for(auto &c:name)if(static_cast<unsigned char>(c)<32)c=' ';
        if(name.empty())name="USB Gamepad";
        uint64_t hash=14695981039346656037ULL;
        for(unsigned char c:name){hash^=c;hash*=1099511628211ULL;}
        char identifier[80]{};std::snprintf(identifier,sizeof(identifier),"%04x-%04x-%04x-%04x-%016llx",identity.bustype,identity.vendor,identity.product,identity.version,static_cast<unsigned long long>(hash));id=identifier;
        std::array<unsigned long,KeyWords> keyCaps{};ioctl(fd,EVIOCGBIT(EV_KEY,sizeof(keyCaps)),keyCaps.data());
        for(unsigned code=0;code<axes.size();++code) {
            input_absinfo a{};if(!ioctl(fd,EVIOCGABS(code),&a))axes[code]={true,a.minimum,a.maximum,a.flat,a.value};
        }
        const bool standard=bit(keyCaps,BTN_GAMEPAD);
        const unsigned base=standard?BTN_GAMEPAD:BTN_JOYSTICK;
        // Linux uses geometry; Xbox-labelled X is west and Y is north.
        const std::array<unsigned,12> targets{{A,B,X,Y,10,11,Back,Start,14,15,12,13}};
        const std::array<unsigned,12> standardCodes{{BTN_SOUTH,BTN_EAST,BTN_WEST,BTN_NORTH,BTN_TL,BTN_TR,BTN_SELECT,BTN_START,BTN_THUMBL,BTN_THUMBR,BTN_TL2,BTN_TR2}};
        const std::array<unsigned,12> legacyCodes{{base+1,base+2,base,base+3,base+4,base+5,base+8,base+9,base+10,base+11,base+6,base+7}};
        for(unsigned n=0;n<targets.size();++n){const unsigned code=standard?standardCodes[n]:legacyCodes[n];if(bit(keyCaps,code))profile[targets[n]]={EV_KEY,code,0};}
        for(auto pair:{std::pair<unsigned,unsigned>{Up,BTN_DPAD_UP},{Down,BTN_DPAD_DOWN},{Left,BTN_DPAD_LEFT},{Right,BTN_DPAD_RIGHT}})
            if(bit(keyCaps,pair.second))profile[pair.first]={EV_KEY,pair.second,0};
        for(unsigned axis:{unsigned(ABS_HAT0X),unsigned(ABS_HAT0Y),unsigned(ABS_X),unsigned(ABS_Y)})if(axes[axis].present) {
            const bool horizontal=axis==ABS_X||axis==ABS_HAT0X;
            if(!profile[horizontal?Left:Up].type)profile[horizontal?Left:Up]={EV_ABS,axis,-1};
            if(!profile[horizontal?Right:Down].type)profile[horizontal?Right:Down]={EV_ABS,axis,1};
        }
        if(axes[ABS_Z].present&&!profile[12].type)profile[12]={EV_ABS,ABS_Z,1};
        if(axes[ABS_RZ].present&&!profile[13].type)profile[13]={EV_ABS,ABS_RZ,1};
        const auto config=root+"/"+id+".map";
        const int configFd=::open(config.c_str(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
        if(configFd>=0) {
            struct stat f{};char data[4097]{};
            const bool valid=!fstat(configFd,&f)&&S_ISREG(f.st_mode)&&f.st_size>0&&f.st_size<=4096;
            const auto bytes=valid?read(configFd,data,static_cast<size_t>(f.st_size)):-1;close(configFd);
            if(!valid||bytes!=f.st_size||!decode(std::string(data,bytes>0?bytes:0),id,profile))profileError="Kayıtlı eşleme okunamadı; varsayılan düzen kullanılıyor.";
        }
        return resync();
    }
private:
    bool latencyClockChecked=false,latencyClock=false;
};
class Hub {
public:
    std::array<std::unique_ptr<Device>,Players> devices;
    uint64_t connects=0,events=0;
    explicit Hub(std::string root=profileRoot(),std::string input="/dev/input"):m_root(std::move(root)),m_input(std::move(input)){}
    void close(){for(auto &d:devices)d.reset();m_scan={};}
    void poll(bool measure=false) {
        for(auto &d:devices)if(d) {
            const auto before=d->eventCount;
            const bool alive=d->poll(measure);events+=d->eventCount-before;
            if(!alive)d.reset();
        }
        const auto now=Clock::now();if(now<m_scan)return;m_scan=now+std::chrono::seconds(1);
        std::error_code error;std::vector<std::string> files;
        for(std::filesystem::directory_iterator it(m_input,error),end;it!=end&&!error;it.increment(error))
            if(it->path().filename().string().rfind("event",0)==0)files.push_back(it->path());
        std::sort(files.begin(),files.end());
        for(const auto &file:files) {
            if(std::any_of(devices.begin(),devices.end(),[&](const auto &d){return d&&d->path==file;}))continue;
            auto slot=std::find_if(devices.begin(),devices.end(),[](const auto &d){return !d;});if(slot==devices.end())break;
            auto d=std::make_unique<Device>();if(d->open(file,m_root)){*slot=std::move(d);++connects;}
        }
    }
    unsigned count() const {return std::count_if(devices.begin(),devices.end(),[](const auto &d){return bool(d);});}
    uint32_t mask(unsigned player) const {return player<Players&&devices[player]?devices[player]->mask():0;}
    template<class Game>
    std::array<uint32_t,Players> pollGame(Game &game,unsigned (&masks)[Players],int lagFd,
                                        uint32_t bootInput=0, unsigned pendingCoreFrames=0) {
        const bool measure=lagFd>=0&&!game.paused.load();
        poll(measure);
        game.padCount.store(count());
        game.padEvents.store(events);
        game.padConnects.store(connects);
        std::array<uint32_t,Players> scripted{};
        mb_present_lag_frame sample{};
        for(unsigned player=0;player<Players;++player){
            const auto buttons=mask(player);
            game.padInput[player].store(buttons);
            const auto remote=game.input[player].load();
            scripted[player]=remote|(player==0?bootInput:0);
            const auto combined=scripted[player]|buttons;
            const auto presses=combined&~masks[player];
            masks[player]=combined;
            if(!measure||!presses)continue;
            if(player==0)sample.remote_mask=presses&remote;
            if(!devices[player])continue;
            for(unsigned bit=0;bit<Count;++bit){
                const auto time=devices[player]->pressTimes[bit];
                if(!(presses&(1U<<bit))||!time)continue;
                if(!sample.count||time<sample.first_ns)sample.first_ns=time;
                sample.last_ns=std::max<uint64_t>(sample.last_ns,time);
                sample.sum_ns+=time;
                ++sample.count;
                if(player==0)sample.remote_mask&=~(1U<<bit);
            }
        }
        if(sample.count||sample.remote_mask){
            sample.sequence=game.frames.load()+1+pendingCoreFrames;
            ioctl(lagFd,MB_PRESENT_INPUT_LAG_FRAME,&sample);
        }
        return scripted;
    }
private:
    std::string m_root,m_input;Clock::time_point m_scan{};
};
} // namespace MagicBoxPad
#endif
