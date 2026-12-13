/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_BACKUP_H
#define ENIGMA_MAGICBOX_BACKUP_H
#include <string>
namespace MagicBox
{
// Encrypted personal settings only. Firmware images never contain these files.
std::string createBackup(const std::string &directory, const std::string &password,
						 const std::string &root = "/etc/enigma2");
void restoreBackup(const std::string &path, const std::string &password,
				   const std::string &root = "/etc/enigma2");
bool backupEntryAllowed(const std::string &name);
} // namespace MagicBox
#endif
