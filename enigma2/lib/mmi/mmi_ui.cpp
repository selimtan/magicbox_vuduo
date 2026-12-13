#include <lib/mmi/mmi_ui.h>
#include <lib/dvb_ci/dvbci_session.h> // for parseLengthField

#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>

#include <lib/base/init.h>
#include <lib/base/init_num.h>
#include <lib/base/eerror.h>
#include <lib/base/estring.h>

eMMI_UI::eMMI_UI(int max_slots)
	:m_max_slots(max_slots)
{
	slotdata = new slot_ui_data[m_max_slots];
	for(int i=0;i<m_max_slots;++i)
	{
		slotdata[i].mmiScreenReady=0;
		slotdata[i].mmiTuplePos=0;
		slotdata[i].state=-1;
	}
}

eMMI_UI::~eMMI_UI()
{
	for(int i=0;i<m_max_slots;++i)
	{
		if (slotdata[i].mmiScreen)
			Py_DECREF(slotdata[i].mmiScreen);
	}
	delete [] slotdata;
}

int eMMI_UI::processMMIData(int slot_id, const unsigned char *tag, const void *data, int len)
{
	switch (tag[2])
	{
	case 0x00:		//Tmmi_close
	{
		unsigned char *d=(unsigned char*)data;
		int timeout=0;
		if (d[0] == 1)
		{
			if (len > 1)
				timeout = d[1];
			else
			{
				eDebug("[eMMI_UI] close tag incorrect.. no timeout given.. assume 5 seconds");
				timeout = 5;
			}
		}
		else if (d[0] > 1)
			eDebug("[eMMI_UI] close tag incorrect.. byte 4 should be 0 or 1");
		mmiScreenClose(slot_id, timeout);
		break;
	}
	case 0x01:
		eDebug("[eMMI_UI] display control");
		if (((unsigned char*)data)[0] != 1)
			eDebug("[eMMI_UI] displeay control failes: expected 1 as first byte, got %d", ((unsigned char*)data)[0]);
		return 1;
	case 0x07:		//Tmenu_enq
	{
		unsigned char *d=(unsigned char*)data;
		unsigned char *max=((unsigned char*)d) + len;
		int textlen = len - 2;
		eDebug("[eMMI_UI] in enq");
		if ((d+2) > max)
			break;
		int blind = *d++ & 1;
		int alen = *d++;
			eDebug("[eMMI_UI] %d bytes text", textlen);
		if ((d+textlen) > max)
			break;
		unsigned char str[textlen + 1];
		memcpy(str, ((unsigned char*)d), textlen);
		str[textlen] = '\0';
		std::string converted_str = convertDVBUTF8(str, textlen, -1, 1, 0);
		eDebug("[eMMI_UI] enq-text: %s", converted_str.c_str());
		mmiScreenEnq(slot_id, blind, alen, (char*)converted_str.c_str());
		break;
	}
	case 0x09:		//Tmenu_last
	case 0x0c:		//Tlist_last
	{
		unsigned char *d=(unsigned char*)data;
		unsigned char *max=((unsigned char*)d) + len;
		int pos = 0;
		eDebug("[eMMI_UI] Tmenu_last");
		if (d > max)
			break;
		int n=*d++;
		if(tag[2] == 0x09)	//menu
			mmiScreenBegin(slot_id, 0);
		else								//list
			mmiScreenBegin(slot_id, 1);
		if (n == 0xFF)
			n=0;
		else
			n++;
		eDebug("[eMMI_UI] %d texts", n);
		for (int i=0; i < (n+3); ++i)
		{
			int textlen;
			if ((d+3) > max)
				break;
			eDebug("[eMMI_UI] text tag: %02x %02x %02x", d[0], d[1], d[2]);
			d+=3;
			d+=eDVBCISession::parseLengthField(d, textlen);
			eDebug("[eMMI_UI] %d bytes text", textlen);
			if ((d+textlen) > max)
				break;
			unsigned char str[textlen + 1];
			memcpy(str, ((unsigned char*)d), textlen);
			str[textlen] = '\0';
			std::string converted_str = convertDVBUTF8(str, textlen, -1, 1, 0);
			mmiScreenAddText(slot_id, pos++, (char*)converted_str.c_str());
			eDebug("[eMMI_UI] %s", converted_str.c_str());
			d += textlen;
		}

		mmiScreenFinish(slot_id);
		break;
	}
	default:
		eDebug("[eMMI_UI] unknown APDU tag 9F 88 %02x", tag[2]);
		break;
	}
	return 0;
}

int eMMI_UI::getState(int slot)
{
	if (slot < m_max_slots)
		return slotdata[slot].state;
	return 0;
}

int eMMI_UI::getDecodingState(int slot)
{
	if (slot < m_max_slots)
		return slotdata[slot].decoding_state;
	return 0;
}

void eMMI_UI::setState(int slot, int newState)
{
	if (slot < m_max_slots)
	{
		slotdata[slot].state = newState;
		stateChanged(slot);
	}
}

void eMMI_UI::setDecodingState(int slot, int newState)
{
	if (slot < m_max_slots)
	{
		if (slotdata[slot].decoding_state == 1 && newState == 2)
			slotdata[slot].decoding_state = 2;
		else if (newState != 2)
			slotdata[slot].decoding_state = newState;
		stateChanged(slot);
	}
}

std::string eMMI_UI::getAppName(int slot)
{
	if (slot < m_max_slots)
		return slotdata[slot].appName;
	return "";
}

void eMMI_UI::setAppName(int slot, const char *name)
{
	if (slot < m_max_slots)
		slotdata[slot].appName = name;
}

int eMMI_UI::availableMMI(int slot)
{
	if (slot < m_max_slots)
		return slotdata[slot].mmiScreenReady;
	return false;
}

// Hardware messages build native data. Python objects are made only on an
// explicit legacy getMMIScreen() call, never by the native receiver path.
int eMMI_UI::mmiScreenClose(int slot, int timeout)
{
	if (slot<0 || slot>=m_max_slots) return 0;
	auto& data=slotdata[slot];
	data.nativeScreen=NativeMMIScreen();
	data.nativeScreen.timeout=timeout;
	data.mmiScreenReady=1; stateChanged(slot); return 0;
}
int eMMI_UI::mmiScreenEnq(int slot,int blind,int answerLen,char* text)
{
	if (slot<0 || slot>=m_max_slots) return 0;
	auto& data=slotdata[slot]; data.nativeScreen=NativeMMIScreen();
	data.nativeScreen.kind=NativeMMIScreen::Enquiry;
	data.nativeScreen.blind=blind; data.nativeScreen.answerLength=answerLen;
	data.nativeScreen.prompt=text?text:"";
	data.mmiScreenReady=1; stateChanged(slot); return 0;
}
int eMMI_UI::mmiScreenBegin(int slot,int listmenu)
{
	if (slot<0 || slot>=m_max_slots) return 0;
	auto& data=slotdata[slot]; data.nativeScreen=NativeMMIScreen();
	data.nativeScreen.kind=listmenu?NativeMMIScreen::List:NativeMMIScreen::Menu;
	data.mmiScreenReady=0; return 0;
}
int eMMI_UI::mmiScreenAddText(int slot,int type,char* value)
{
	if (slot<0 || slot>=m_max_slots) return 0;
	auto& texts=slotdata[slot].nativeScreen.texts;
	if(texts.size()<256) texts.push_back({type,value?std::string(value).substr(0,8192):""});
	return 0;
}
int eMMI_UI::mmiScreenFinish(int slot)
{
	if(slot>=0 && slot<m_max_slots){slotdata[slot].mmiScreenReady=1;stateChanged(slot);}
	return 0;
}
void eMMI_UI::mmiSessionDestroyed(int slot) {mmiScreenClose(slot,0);}
NativeMMIScreen eMMI_UI::getNativeScreen(int slot)
{
	if(slot<0 || slot>=m_max_slots) return {};
	slotdata[slot].mmiScreenReady=0;return slotdata[slot].nativeScreen;
}
PyObject* eMMI_UI::getMMIScreen(int slot)
{
	if(!Py_IsInitialized()) return nullptr;
	if(slot<0 || slot>=m_max_slots || !slotdata[slot].mmiScreenReady) Py_RETURN_NONE;
	const auto screen=getNativeScreen(slot);
	PyObject* list=PyList_New(0);
	PyObject* header=nullptr;
	if(screen.kind==NativeMMIScreen::Closed) header=Py_BuildValue("(si)","CLOSE",screen.timeout);
	else if(screen.kind==NativeMMIScreen::Enquiry) header=Py_BuildValue("(s)","ENQ");
	else header=Py_BuildValue("(s)",screen.kind==NativeMMIScreen::Menu?"MENU":"LIST");
	PyList_Append(list,header);Py_DECREF(header);
	if(screen.kind==NativeMMIScreen::Enquiry){
		PyObject* row=Py_BuildValue("(sisi)","PIN",screen.answerLength,screen.prompt.c_str(),screen.blind?1:0);
		PyList_Append(list,row);Py_DECREF(row);
	}
	for(const auto& text:screen.texts){
		const char* kind=text.type==0?"TITLE":text.type==1?"SUBTITLE":text.type==2?"BOTTOM":"TEXT";
		PyObject* row=Py_BuildValue("(ssi)",kind,text.value.c_str(),text.type>2?text.type-2:-1);
		PyList_Append(list,row);Py_DECREF(row);
	}
	return list;
}
