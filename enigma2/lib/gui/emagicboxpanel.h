/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_GUI_EMAGICBOXPANEL_H
#define ENIGMA_GUI_EMAGICBOXPANEL_H
#include <functional>
#include <lib/gui/emagicboxframe.h>
#include <string>
#include <utility>
#include <vector>

class eMagicBoxPanel : public eMagicBoxFrame
{
  public:
	struct Row
	{
		enum Kind
		{
			Action,
			Entry,
			Choice,
			ReadOnly
		} kind = Action;
		std::string label, value, key;
		std::vector<std::pair<std::string, std::string>> choices;
		bool secret = false;
	};
	explicit eMagicBoxPanel(eWidget *parent);
	void setPage(const std::string &title, std::vector<Row> rows, const std::string &accept = "");
	const std::vector<Row> &rows() const
	{
		return m_rows;
	}
	std::string selectedLabel() const
	{
		return m_index >= 0 && static_cast<size_t>(m_index) < m_rows.size() ? m_rows[m_index].label : "";
	}
	void setMessage(const std::string &message);
	bool key(int code, int flags);
	std::function<void(int)> selected;
	std::function<void()> accepted, cancelled;

  protected:
	int event(int event, void *data = nullptr, void *data2 = nullptr) override;

  private:
	std::vector<Row> m_rows;
	std::string m_message, m_accept, m_edit;
	int m_index = 0, m_key = 0;
	bool m_keyboard = false, m_upper = false;
	void beginEdit();
	void paint(gPainter &painter);
	std::vector<std::string> characters() const;
};
#endif
