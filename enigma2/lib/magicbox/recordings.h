/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_RECORDINGS_H
#define ENIGMA_MAGICBOX_RECORDINGS_H
#include <ctime>
#include <functional>
#include <lib/base/ebase.h>
#include <lib/nav/core.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace MagicBox
{
class Settings;
class Recordings : public sigc::trackable
{
  public:
	struct Timer
	{
		std::string name, reference, directory;
		time_t begin = 0, end = 0;
		int repeated = 0;
		bool disabled = false, justplay = false, active = false;
	};
	Recordings(eNavigation *navigation, Settings &settings);
	~Recordings();
	std::vector<Timer> timers() const;
	void recordNow(int minutes);
	void stopOrRemove(size_t index);
	bool dueSoon(int seconds = 600) const;
	bool growingFile(const std::string &path) const;
	time_t nextWakeup() const;
	std::function<void()> changed;

  private:
	struct State;
	std::unique_ptr<State> m;
	void tick();
	void event(iRecordableService *service, int event);
};
} // namespace MagicBox
#endif
