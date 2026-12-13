/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_RESUME_H
#define ENIGMA_MAGICBOX_RESUME_H
#include <cstdint>
#include <string>
namespace MagicBox
{
std::int64_t resumePosition(const std::string &media,
							const std::string &root = "/etc/enigma2/magicbox-media");
void saveResume(const std::string &media, std::int64_t position, std::int64_t length,
				const std::string &root = "/etc/enigma2/magicbox-media");
} // namespace MagicBox
#endif
