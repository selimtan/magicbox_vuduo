#include <lib/magicbox/keyboard.h>
/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <algorithm>
#include <lib/driver/rc.h>
#include <lib/gdi/gfont.h>
#include <lib/gui/emagicboxdrawing.h>
#include <lib/gui/emagicboxframe.h>
#include <lib/gui/emagicboxpanel.h>
#include <linux/input.h>

namespace
{
std::vector<std::string> utf8(const std::string &text)
{
	std::vector<std::string> result;
	for (size_t at = 0; at < text.size();)
	{
		unsigned char c = text[at];
		const size_t length = c < 128 ? 1 : c < 224 ? 2 : c < 240 ? 3 : 4;
		result.push_back(text.substr(at, length));
		at += length;
	}
	return result;
}
void eraseLast(std::string &text)
{
	if (text.empty())
		return;
	size_t at = text.size() - 1;
	while (at && (static_cast<unsigned char>(text[at]) & 192) == 128)
		--at;
	text.resize(at);
}
std::string visible(const std::string &value, bool secret)
{
	return secret ? std::string(utf8(value).size(), '*') : value;
}
} // namespace
eMagicBoxPanel::eMagicBoxPanel(eWidget *parent) : eMagicBoxFrame(parent)
{
}
void eMagicBoxPanel::setPage(const std::string &title, std::vector<Row> rows, const std::string &accept)
{
	m_rows = std::move(rows);
	m_index = 0;
	m_keyboard = false;
	m_edit.clear();
	m_message.clear();
	m_accept = accept;
	setText(title);
	setKeys("Geri", accept, "", "");
	invalidate();
}
void eMagicBoxPanel::setMessage(const std::string &message)
{
	m_message = message;
	invalidate();
}
std::vector<std::string> eMagicBoxPanel::characters() const
{
	return utf8(MagicBox::keyboardCharacters(m_upper));
}
void eMagicBoxPanel::beginEdit()
{
	if (m_index < 0 || m_index >= static_cast<int>(m_rows.size()))
		return;
	m_edit = m_rows[m_index].value;
	m_keyboard = true;
	m_key = 0;
	setKeys("Vazgeç", "Tamam", "Sil", "Büyük / küçük");
	invalidate();
}
bool eMagicBoxPanel::key(int code, int flags)
{
	if (flags & (eRCKey::flagBreak | eRCKey::flagLong))
		return true;
	if (m_keyboard)
	{
		auto keys = characters();
		if (code == KEY_EXIT || code == KEY_RED)
		{
			m_keyboard = false;
			m_edit.clear();
			setKeys("Geri", m_accept, "", "");
		}
		else if (code == KEY_GREEN)
		{
			m_rows[m_index].value = m_edit;
			m_edit.clear();
			m_keyboard = false;
			setKeys("Geri", m_accept, "", "");
		}
		else if (code == KEY_YELLOW || code == KEY_BACKSPACE)
			eraseLast(m_edit);
		else if (code == KEY_BLUE)
			m_upper = !m_upper;
		else if (code == KEY_LEFT)
			m_key = std::max(0, m_key - 1);
		else if (code == KEY_RIGHT)
			m_key = std::min(static_cast<int>(keys.size()) - 1, m_key + 1);
		else if (code == KEY_UP)
			m_key = std::max(0, m_key - 12);
		else if (code == KEY_DOWN)
			m_key = std::min(static_cast<int>(keys.size()) - 1, m_key + 12);
		else if (code == KEY_OK && m_edit.size() < 2048)
			m_edit += keys[m_key];
		invalidate();
		return true;
	}
	if (code == KEY_EXIT || code == KEY_RED)
	{
		auto callback = cancelled;
		if (callback)
			callback();
		return true;
	}
	if (code == KEY_GREEN)
	{
		auto callback = accepted;
		if (callback && !m_accept.empty())
			callback();
		return true;
	}
	if (m_rows.empty())
		return true;
	auto &row = m_rows[m_index];
	if (code >= KEY_1 && code <= KEY_0 && row.kind == Row::Entry && row.secret)
	{
		if (row.value.size() < 32)
			row.value += code == KEY_0 ? '0' : static_cast<char>('1' + code - KEY_1);
	}
	else if (code == KEY_YELLOW && row.kind == Row::Entry)
		eraseLast(row.value);
	else if (code == KEY_UP)
		m_index = std::max(0, m_index - 1);
	else if (code == KEY_DOWN)
		m_index = std::min(static_cast<int>(m_rows.size()) - 1, m_index + 1);
	else if ((code == KEY_LEFT || code == KEY_RIGHT) && row.kind == Row::Choice && !row.choices.empty())
	{
		auto at = std::find_if(row.choices.begin(), row.choices.end(),
							   [&](const auto &item) { return item.second == row.value; });
		int index = at == row.choices.end() ? 0 : static_cast<int>(at - row.choices.begin());
		index =
			(index + (code == KEY_RIGHT ? 1 : static_cast<int>(row.choices.size()) - 1)) % row.choices.size();
		row.value = row.choices[index].second;
	}
	else if (code == KEY_OK)
	{
		if (row.kind == Row::Entry)
			beginEdit();
		else if (row.kind == Row::Action)
		{
			auto callback = selected;
			if (callback)
				callback(m_index);
		}
	}
	invalidate();
	return true;
}
void eMagicBoxPanel::paint(gPainter &painter)
{
	const int w = size().width(), h = size().height();
	if (!w || !h)
		return;
	const MagicBoxDrawing::Layout layout(size());
	auto rect = [&](int x, int y, int a, int b)
	{ return layout.box(x, y, a, b); };
	ePtr<gFont> font = layout.font(24);
	auto text = [&](int x, int y, int a, int b, const std::string &value, unsigned color, bool center = false)
	{
		painter.setFont(font);
		painter.setForegroundColor(gRGB(color));
		painter.renderText(rect(x, y, a, b), value,
						   gPainter::RT_VALIGN_CENTER | gPainter::RT_ELLIPSIS | gPainter::RT_BLEND |
							   (center ? gPainter::RT_HALIGN_CENTER : gPainter::RT_HALIGN_LEFT));
	};
	auto fill = [&](int x, int y, int a, int b, unsigned color)
	{
		painter.setForegroundColor(gRGB(color));
		painter.fill(rect(x, y, a, b));
	};
	if (m_keyboard)
	{
		auto keys = characters();
		text(65, 224, 1150, 42, m_rows[m_index].label, 0xabc9dc);
		fill(65, 272, 1150, 48, 0x104778);
		text(80, 272, 1120, 48, visible(m_edit, m_rows[m_index].secret), 0xffdf54);
		for (size_t i = 0; i < keys.size(); ++i)
		{
			const int x = 65 + static_cast<int>(i % 12) * 96, y = 337 + static_cast<int>(i / 12) * 43;
			fill(x, y, 91, 39, static_cast<int>(i) == m_key ? 0x104778 : 0x07142f);
			text(x, y, 91, 39, keys[i] == " " ? "Boşluk" : keys[i],
				 static_cast<int>(i) == m_key ? 0xffdf54 : 0xedf6ff, true);
		}
	}
	else
	{
		const int first = m_index / 8 * 8;
		for (int index = first; index < std::min(first + 8, static_cast<int>(m_rows.size())); ++index)
		{
			const auto &row = m_rows[index];
			const int y = 229 + (index - first) * 43;
			fill(57, y, 1164, 40, index == m_index ? 0x104778 : 0x07142f);
			std::string value = visible(row.value, row.secret);
			for (const auto &choice : row.choices)
				if (choice.second == row.value)
				{
					value = choice.first;
					break;
				}
			text(72, y, value.empty() ? 1128 : 500, 40, row.label, index == m_index ? 0xffdf54 : 0xedf6ff);
			if (!value.empty())
				text(590, y, 610, 40, value, 0xabc9dc);
		}
		text(65, 581, 1150, 37, m_message, 0xabc9dc);
	}
}
int eMagicBoxPanel::event(int event, void *data, void *data2)
{
	if (event == evtPaint)
	{
		// A child frame paints after its parent and clips away the form rows.
		// Paint the shared frame first, then the native form on the same widget.
		eMagicBoxFrame::event(event, data, data2);
		paint(*static_cast<gPainter *>(data2));
		return 0;
	}
	return eMagicBoxFrame::event(event, data, data2);
}
