/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_NATIVECONFIG_H
#define ENIGMA_MAGICBOX_NATIVECONFIG_H
#include <lib/base/nconfig.h>
#include <lib/magicbox/config.h>
#include <utility>
class eMagicBoxConfig : public eConfigManager
{
  public:
	MagicBox::Settings settings;
	explicit eMagicBoxConfig(std::string path = "/etc/enigma2/settings") : settings(std::move(path)) {}

  protected:
	std::string getConfig(const char *key) override
	{
		if (!key)
			return {};
		static const std::map<std::string, std::string> defaults = {
			{"config.usage.timeshift_path", "/media/hdd/"},
			{"config.osd.language", "tr_TR"},
			{"config.misc.radiopic", "/usr/share/enigma2/radio.mvi"},
			{"config.misc.blackradiopic", "/usr/share/enigma2/black.mvi"},
			{"config.subtitles.subtitle_alignment", "center"},
			{"config.autolanguage.audio_autoselect1", "tur"},
			{"config.autolanguage.audio_autoselect2", "eng"},
			{"config.autolanguage.audio_usecache", "True"},
			{"config.autolanguage.subtitle_usecache", "True"}};
		const auto fallback = defaults.find(key);
		return settings.get(key, fallback == defaults.end() ? "" : fallback->second);
	}
};
#endif
