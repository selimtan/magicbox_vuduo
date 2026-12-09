/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_GUI_EMAGICBOXGAMEPAD_H
#define ENIGMA_GUI_EMAGICBOXGAMEPAD_H
#include <lib/gui/emagicboxframe.h>
#include <lib/magicbox/gamepadmapping.h>
#include <functional>

class eMagicBoxGamepad : public eMagicBoxFrame {
public:
    eMagicBoxGamepad(eWidget *parent,MagicBoxPad::Hub &hub);
    void open(bool fromGames);
    void dismiss();
    void tick();
    bool key(int code,int flags);
    std::string metrics();
    std::function<void()> closed;
protected:
    int event(int event,void *data=nullptr,void *data2=nullptr) override;
private:
    MagicBoxPad::Hub &m_hub;
    MagicBoxPad::Mapping m_mapping;
    unsigned m_player=0;
    std::string m_identity,m_name,m_message;
    uint32_t m_mask=0;
    void selectNext();
    void finish(bool save);
    void paint(gPainter &painter);
};
#endif
