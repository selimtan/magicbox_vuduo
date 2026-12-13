/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_FRONTPANEL_H
#define ENIGMA_MAGICBOX_FRONTPANEL_H

#include <string>

namespace MagicBox
{
class FrontPanelText
{
  public:
	bool setTitle(const std::string &section, const std::string &title);
	std::string frame() const;
	void advance();
	bool scrolls() const { return m_text.size() > itemWidth(); }
	bool atEdge() const { return m_offset == 0 || m_offset + itemWidth() == m_text.size(); }

  private:
	static constexpr size_t Width = 16;
	size_t itemWidth() const { return Width - m_prefix.size(); }
	std::string m_section, m_title, m_prefix, m_text;
	size_t m_offset = 0;
};
}
#endif
