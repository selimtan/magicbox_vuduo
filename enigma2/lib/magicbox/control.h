/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_CONTROL_H
#define ENIGMA_MAGICBOX_CONTROL_H
#include <functional>
#include <lib/base/ebase.h>
#include <string>

namespace MagicBox
{
// Local root-only diagnostics/control. The native UI does not need OpenWebif,
// a Python session or an HTTP listener to receive a key or report its state.
class Control : public sigc::trackable
{
  public:
	explicit Control(std::function<std::string(const std::string &)> handler);
	~Control();

  private:
	std::function<std::string(const std::string &)> m_handler;
	int m_fd = -1;
	ePtr<eSocketNotifier> m_notifier;
	void receive(int what);
};
} // namespace MagicBox
#endif
