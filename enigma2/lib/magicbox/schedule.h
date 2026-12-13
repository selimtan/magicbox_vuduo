/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_SCHEDULE_H
#define ENIGMA_MAGICBOX_SCHEDULE_H
#include <ctime>
#include <lib/magicbox/utf8.h>
#include <string>
namespace MagicBox
{
// Weekday bits are Monday=0 ... Sunday=6, matching existing timers.xml.
inline time_t nextRepeatedStart(time_t original, time_t now, unsigned weekdays)
{
	if (!(weekdays & 127))
		return 0;
	tm clock{}, today{};
	if (!localtime_r(&original, &clock) || !localtime_r(&now, &today))
		return 0;
	today.tm_hour = clock.tm_hour;
	today.tm_min = clock.tm_min;
	today.tm_sec = clock.tm_sec;
	for (int day = 0; day <= 7; ++day)
	{
		tm next = today;
		next.tm_mday += day;
		next.tm_isdst = -1;
		const auto stamp = mktime(&next);
		if (stamp > now && (weekdays & (1 << ((next.tm_wday + 6) % 7))))
			return stamp;
	}
	return 0;
}
inline std::string recordingTitle(const std::string &name)
{
	auto title = repairUTF8(name.data(), name.size());
	for (char &c : title)
		if (static_cast<unsigned char>(c) < 32 || std::string("/\\:*?\"<>|").find(c) != std::string::npos)
			c = '_';
	if (title.size() > 160)
	{
		size_t end = 160;
		while (end && (static_cast<unsigned char>(title[end]) & 192) == 128)
			--end;
		title.resize(end);
	}
	while (!title.empty() && (title.back() == ' ' || title.back() == '.'))
		title.pop_back();
	return title.empty() ? "Kayıt" : title;
}
} // namespace MagicBox
#endif
