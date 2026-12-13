/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <lib/gui/emagicboxgamepad.h>
#include <lib/gui/emagicboxdrawing.h>
#include <lib/driver/rc.h>
#include <lib/gdi/gfont.h>
#include <json-c/json.h>
#include <cmath>

eMagicBoxGamepad::eMagicBoxGamepad(eWidget *parent,MagicBoxPad::Hub &hub):eMagicBoxFrame(parent),m_hub(hub) {hide();}
void eMagicBoxGamepad::open(bool fromGames) {
    m_identity.clear();m_message.clear();m_player=0;m_mapping.reset({});
    setText(fromGames ? "Games  ›  Settings  ›  Gamepad Options" : "Settings  ›  Gamepad Settings");
    setKeys("Geri", "Eşle / kaydet", "", MagicBoxDrawing::scartLayout() ? "Sonraki kol" : "Sonraki gamepad");
    show();tick();
}
void eMagicBoxGamepad::dismiss() {hide();m_identity.clear();m_name.clear();m_mask=0;m_mapping.reset({});}
void eMagicBoxGamepad::selectNext() {
    if(m_mapping.mapping)return;
    for(unsigned n=1;n<=MagicBoxPad::Players;++n) {
        const auto player=(m_player+n)%MagicBoxPad::Players;
        if(m_hub.devices[player]){m_player=player;m_identity.clear();tick();break;}
    }
}
void eMagicBoxGamepad::finish(bool save) {
    if(save) {
        auto *pad=m_hub.devices[m_player].get();
        if(!pad||pad->id!=m_identity){m_message="Gamepad bağlantısı kesildi; eşleme kaydedilmedi.";invalidate();return;}
        try {
            MagicBoxPad::saveProfile(MagicBoxPad::profileRoot(),pad->id,m_mapping.draft);
            pad->profile=m_mapping.draft;m_message="Gamepad eşlemesi kaydedildi.";
        }catch(const std::exception &error){m_message=error.what();invalidate();return;}
    }
    auto callback=closed;dismiss();if(callback)callback();
}
void eMagicBoxGamepad::tick() {
    if(!isVisible())return;
    auto *pad=m_hub.devices[m_player].get();
    if(!pad) {
        if(!m_identity.empty()) {
            m_identity.clear();m_name.clear();m_mapping.reset({});m_mask=0;
            m_message="Gamepad çıkarıldı. Kaydedilmeyen eşleme iptal edildi.";invalidate();
        }
        for(unsigned n=0;n<MagicBoxPad::Players;++n)if(m_hub.devices[n]){m_player=n;pad=m_hub.devices[n].get();break;}
        if(!pad)return;
    }
    if(pad->id!=m_identity) {
        m_identity=pad->id;m_name=pad->id.rfind("0003-046d-c21d-",0)==0?"Logitech F310":pad->name;m_mapping.reset(pad->profile);
        m_message=pad->profileError;invalidate();
    }
    const auto oldStep=m_mapping.step;const auto oldMode=m_mapping.mapping;const auto oldMessage=m_mapping.message;
    const auto result=m_mapping.update(*pad,MagicBoxPad::Clock::now());
    if(result==MagicBoxPad::Mapping::Save){finish(true);return;}
    if(result==MagicBoxPad::Mapping::Cancel){finish(false);return;}
    if(oldMode!=m_mapping.mapping) {m_message.clear();setKeys("Vazgeç","Kaydet","","Atla");}
    const auto mask=m_hub.mask(m_player);
    if(oldStep!=m_mapping.step||oldMode!=m_mapping.mapping||oldMessage!=m_mapping.message||m_mask!=mask) {
        m_mask=mask;invalidate();
    }
}
bool eMagicBoxGamepad::key(int code,int flags) {
    if(flags&(eRCKey::flagBreak|eRCKey::flagLong|eRCKey::flagRepeat))return true;
    if(code==KEY_EXIT||code==KEY_RED||code==KEY_MENU){finish(false);return true;}
    if(code==KEY_GREEN) {
        if(m_identity.empty())return true;
        if(m_mapping.mapping)finish(true);
        else{m_mapping.begin();m_message.clear();setKeys("Vazgeç","Kaydet","","Atla");invalidate();}
    }else if(code==KEY_BLUE) {
        if(m_mapping.mapping){m_mapping.skip();invalidate();}else selectNext();
    }else if((code==KEY_LEFT||code==KEY_RIGHT)&&!m_mapping.mapping)selectNext();
    return true;
}
void eMagicBoxGamepad::paint(gPainter &p) {
    const MagicBoxDrawing::Layout layout(this->size());
    auto box=[&](int x,int y,int a,int b){return layout.scart?layout.scartBox(x,y,a,b):layout.box(x,y,a,b);};
    auto fill=[&](int x,int y,int a,int b,unsigned color){p.setForegroundColor(gRGB(color));p.fill(box(x,y,a,b));};
    auto text=[&](int x,int y,int a,int b,const std::string &s,unsigned color,int size=22,bool center=false){
        p.setFont(layout.scart?layout.scartFont(size):layout.font(size));p.setForegroundColor(gRGB(color));
        p.renderText(box(x,y,a,b),s,gPainter::RT_VALIGN_CENTER|gPainter::RT_ELLIPSIS|gPainter::RT_BLEND|(center?gPainter::RT_HALIGN_CENTER:0));
    };
    auto ellipse=[&](int cx,int cy,int rx,int ry,unsigned color){
        // Horizontal bands keep the diagram native and inexpensive on the Duo OSD.
        const int band = layout.scart ? 4 : 3;
        for(int y=-ry;y<ry;y+=band){const int a=std::sqrt(std::max(0.0,1.0-double(y*y)/(ry*ry)))*rx;fill(cx-a,cy+y,a*2,band,color);}
    };
    auto button=[&](unsigned bit,int x,int y,int a,int b,int size=20){
        const bool target=m_mapping.mapping&&m_mapping.target()==bit;
        const unsigned color=target?0xffc83d:(m_mask&(1U<<bit))?0x37d9aa:0x0b1b31;
        fill(x,y,a,b,color);text(x,y,a,b,MagicBoxPad::label(bit),target?0x07142f:0xedf6ff,size,true);
    };
    const std::string name=m_identity.empty()?"Gamepad bekleniyor…":m_name+"  ·  Oyuncu "+std::to_string(m_player+1);
    const std::string step=m_identity.empty()?"USB gamepad takın. Desteklenen cihazlar otomatik bulunur.":
        m_mapping.mapping?"Eşleme  "+std::to_string(std::min(m_mapping.step+1,MagicBoxPad::Count))+" / 16  ·  Tuşa basın, bırakın, sonraki tuşa geçin.":"Tuşları deneyin. Eşlemeye başlamak için Start'a 2 saniye basılı tutun.";
    const unsigned target=m_mapping.target();
    const bool choosingButton=m_mapping.mapping&&target<MagicBoxPad::Count;
    const std::string heading=m_mapping.mapping?(choosingButton?std::string("Şimdi: ")+MagicBoxPad::label(target):"Hazır"):"Canlı tuş testi";
    const char *prompt=choosingButton?"Bu tuşa basıp bırakın.":"Basılı tuşlar yeşil yanar.";
    const std::string message=!m_message.empty()?m_message:m_mapping.message.empty()?"Back: jeton  ·  Start: oyuncu başlat  ·  D-pad / sol analog: yön":m_mapping.message;

    if(layout.scart) {
        text(65,191,638,27,name,0xedf6ff,21);
        text(65,219,638,24,step,0xabc9dc,16);

        fill(121,289,294,100,0x18385b);
        fill(138,267,250,71,0x18385b);
        ellipse(138,355,62,64,0x18385b);
        ellipse(390,355,62,64,0x18385b);
        button(12,106,252,64,24,15);button(13,358,252,64,24,15);
        button(10,106,280,64,24,15);button(11,358,280,64,24,15);
        button(MagicBoxPad::Up,127,308,68,25,15);
        button(MagicBoxPad::Down,127,362,68,25,15);
        button(MagicBoxPad::Left,79,335,48,25,15);
        button(MagicBoxPad::Right,195,335,48,25,15);
        button(MagicBoxPad::Back,206,302,58,24,15);
        button(MagicBoxPad::Start,269,302,63,24,15);
        ellipse(232,386,25,24,0x0b1b31);
        ellipse(302,386,25,24,0x0b1b31);
        button(14,212,375,40,22,15);button(15,282,375,40,22,15);
        button(MagicBoxPad::X,337,335,34,25,16);
        button(MagicBoxPad::Y,373,308,34,25,16);
        button(MagicBoxPad::A,373,362,34,25,16);
        button(MagicBoxPad::B,409,335,34,25,16);

        fill(470,250,233,178,0x102641);
        text(485,260,203,29,heading,0xffd641,20);
        text(485,288,203,24,prompt,0xabc9dc,15);
        fill(485,317,203,1,0x244d6f);
        text(485,325,203,22,"Start’a 2 sn basın",0xedf6ff,16);
        text(485,347,203,21,"Başlat / kaydet",0xabc9dc,15);
        text(485,372,203,22,"Back / B’ye 2 sn basın",0xedf6ff,16);
        text(485,394,203,21,"Vazgeç",0xabc9dc,15);
        text(65,435,638,25,message,0xffd641,16);
        return;
    }

    text(65,227,1145,34,name,0xedf6ff,26);
    text(65,264,1145,29,step,0xabc9dc,21);
    // Controller silhouette, with labelled shoulders, sticks, D-pad and face buttons.
    fill(197,335,582,148,0x18385b);ellipse(260,440,110,107,0x18385b);ellipse(716,440,110,107,0x18385b);
    fill(265,315,444,52,0x18385b);
    button(12,220,300,95,31);button(13,659,300,95,31);
    button(10,220,338,95,31);button(11,659,338,95,31);
    button(MagicBoxPad::X,640,409,53,42);button(MagicBoxPad::Y,700,367,53,42);
    button(MagicBoxPad::A,700,453,53,42);button(MagicBoxPad::B,760,409,53,42);
    button(MagicBoxPad::Up,248,381,62,40,15);button(MagicBoxPad::Down,248,463,62,40,15);
    button(MagicBoxPad::Left,192,422,62,40,15);button(MagicBoxPad::Right,306,422,62,40,15);
    button(MagicBoxPad::Back,411,385,71,32);button(MagicBoxPad::Start,497,385,71,32);
    ellipse(420,480,38,38,0x0b1b31);ellipse(555,480,38,38,0x0b1b31);
    button(14,393,463,54,34);button(15,528,463,54,34);
    text(875,318,325,45,heading,0xffd641,29);
    text(875,367,325,58,prompt,0xabc9dc,21);
    text(875,440,325,40,"Start uzun: başlat / kaydet",0xedf6ff,21);
    text(875,480,325,40,"Back / B uzun: vazgeç",0xedf6ff,21);
    text(65,553,1145,40,message,0xffd641,22);
}
int eMagicBoxGamepad::event(int event,void *data,void *data2) {
    if(event!=evtPaint)return eMagicBoxFrame::event(event,data,data2);
    eMagicBoxFrame::event(event,data,data2);paint(*static_cast<gPainter *>(data2));return 0;
}
std::string eMagicBoxGamepad::metrics() {
    auto *value=json_object_new_object();
    json_object_object_add(value,"gamepad_settings_open",json_object_new_boolean(isVisible()));
    json_object_object_add(value,"gamepad_mapping",json_object_new_boolean(m_mapping.mapping));
    json_object_object_add(value,"gamepad_mapping_step",json_object_new_int(m_mapping.step));
    json_object_object_add(value,"gamepad_mapping_target",json_object_new_string(MagicBoxPad::label(m_mapping.target())));
    json_object_object_add(value,"gamepad_name",json_object_new_string(m_name.c_str()));
    json_object_object_add(value,"gamepad_identity",json_object_new_string(m_identity.c_str()));
    json_object_object_add(value,"gamepad_count",json_object_new_int(m_hub.count()));
    json_object_object_add(value,"gamepad_mask",json_object_new_int(m_mask));
    json_object_object_add(value,"gamepad_events",json_object_new_int64(m_hub.events));
    std::string result=json_object_to_json_string_ext(value,JSON_C_TO_STRING_PLAIN);json_object_put(value);return result;
}
