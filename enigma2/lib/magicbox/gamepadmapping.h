/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MAGICBOX_GAMEPAD_MAPPING_H
#define MAGICBOX_GAMEPAD_MAPPING_H
#include "gamepad.h"

namespace MagicBoxPad {
class Mapping {
public:
    enum Result { None, Save, Cancel };
    static constexpr auto Hold = std::chrono::milliseconds(2000);
    Profile draft{}, original{};
    bool mapping=false;
    unsigned step=0;
    std::string message;
    void reset(const Profile &p) {
        original=draft=p;mapping=false;step=0;m_assigned=0;m_pending={};m_neutral=true;
        m_start=m_back={};m_startFired=m_backFired=false;message.clear();
    }
    void begin() {
        draft=original;mapping=true;step=0;m_assigned=0;m_pending={};m_neutral=true;
        message="X tuşuna basıp bırakın.";
    }
    unsigned target() const {return step<Count?Order[step]:Count;}
    void skip() {
        if(!mapping||step>=Count)return;
        draft[target()]={};m_assigned|=1U<<target();++step;m_pending={};m_neutral=true;instruction();
    }
    Result update(const Device &device,Clock::time_point now) {
        const auto held=[&](unsigned n){return device.active(original[n]) || ((m_assigned&(1U<<n))&&device.active(draft[n]));};
        const bool start=held(Start),back=held(Back)||held(B);
        if(hold(start,m_start,m_startFired,now)) {
            m_pending={};m_neutral=true;
            if(!mapping){begin();return None;}
            if(!validProfile(draft)){message="Start ve Back atanmadan kayıt yapılamaz. Eksik tuşları eşleyin.";return None;}
            return Save;
        }
        if(hold(back,m_back,m_backFired,now)){m_pending={};return Cancel;}
        if(!mapping)return None;
        if(m_neutral){if(device.activeBindings().empty())m_neutral=false;return None;}
        if(step>=Count)return None;
        // Commit on release: a held Start / Back remains a command, never an assignment.
        for(const auto &event:device.transitions) {
            if(!m_pending.type && event.pressed)m_pending=event.binding;
            else if(m_pending.type && event.binding==m_pending && !event.pressed) {
                if(!m_startFired&&!m_backFired)assign(m_pending);
                m_pending={};m_neutral=true;break;
            }
        }
        return None;
    }
private:
    Binding m_pending{};bool m_neutral=true,m_startFired=false,m_backFired=false;
    uint32_t m_assigned=0;Clock::time_point m_start{},m_back{};
    static bool hold(bool down,Clock::time_point &since,bool &fired,Clock::time_point now) {
        if(!down){since={};fired=false;return false;}
        if(since==Clock::time_point{})since=now;
        if(!fired&&now-since>=Hold){fired=true;return true;}
        return false;
    }
    void instruction() {
        message=step<Count?std::string(label(target()))+" tuşuna basıp bırakın.":"Eşleme tamamlandı. Kaydetmek için Start'a 2 saniye basılı tutun.";
    }
    void assign(const Binding &binding) {
        const auto n=target();
        for(unsigned other=0;other<Count;++other)if(other!=n&&draft[other]==binding&&(m_assigned&(1U<<other))) {
            message=std::string("Bu giriş ")+label(other)+" için seçildi. Farklı bir tuş kullanın.";return;
        }
        for(unsigned other=0;other<Count;++other)if(other!=n&&draft[other]==binding)draft[other]={};
        draft[n]=binding;m_assigned|=1U<<n;++step;instruction();
    }
};
} // namespace MagicBoxPad
#endif
