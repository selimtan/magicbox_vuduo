/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "frontpanel.h"
#include "utf8.h"

#include <glib.h>
#include <memory>

namespace MagicBox
{
namespace
{
std::string panelText(const std::string &title)
{
	const auto valid = repairUTF8(title.data(), title.size());
	std::unique_ptr<gchar, decltype(&g_free)> normalized(
		g_utf8_normalize(valid.c_str(), -1, G_NORMALIZE_NFKD), g_free);
	std::string text;
	bool space = false;
	for (auto cursor = normalized.get(); cursor && *cursor; cursor = g_utf8_next_char(cursor))
	{
		auto character = g_utf8_get_char(cursor);
		if (g_unichar_ismark(character) || g_unichar_type(character) == G_UNICODE_FORMAT)
			continue;
		if (character == U'ı') character = 'i';
		if (character == U'’') character = '\'';
		if (g_unichar_type(character) == G_UNICODE_DASH_PUNCTUATION) character = '-';
		if (character >= '!' && character <= '~')
		{
			if (space && !text.empty()) text += ' ';
			text += static_cast<char>(character);
			space = false;
		}
		else
			space = true;
	}
	return text;
}
}

bool FrontPanelText::setTitle(const std::string &section, const std::string &title)
{
	if (section == m_section && title == m_title && !m_text.empty())
		return false;
	m_section = section;
	m_title = title;
	m_text = panelText(title);
	m_prefix.clear();
	if (m_text.empty())
		m_text = section.empty() ? "Magic Box OS" : section;
	else if (!section.empty())
		m_prefix = section.substr(0, Width - 3) + ": ";
	m_offset = 0;
	return true;
}

std::string FrontPanelText::frame() const
{
	auto visible = m_prefix + m_text.substr(m_offset, itemWidth());
	visible.resize(Width, ' ');
	return visible;
}

void FrontPanelText::advance()
{
	m_offset = m_offset + itemWidth() < m_text.size() ? m_offset + 1 : 0;
}
}
