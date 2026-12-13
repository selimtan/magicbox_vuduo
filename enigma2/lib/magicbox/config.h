/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_CONFIG_H
#define ENIGMA_MAGICBOX_CONFIG_H
#include <map>
#include <mutex>
#include <string>

namespace MagicBox
{

void writeFileAtomic(const std::string &path, const std::string &data, unsigned mode = 0600);

// The native application reads/writes the existing Enigma2 settings file.
// No Python ConfigElement, config query callback or session is involved.
class Settings
{
  public:
	explicit Settings(std::string path = "/etc/enigma2/settings");
	std::string get(const std::string &key, const std::string &fallback = "") const;
	int integer(const std::string &key, int fallback = 0) const;
	bool boolean(const std::string &key, bool fallback = false) const;
	void update(const std::map<std::string, std::string> &changes);
	void reload();

  private:
	std::string m_path;
	mutable std::mutex m_mutex;
	std::map<std::string, std::string> m_values;
};

} // namespace MagicBox
#endif
