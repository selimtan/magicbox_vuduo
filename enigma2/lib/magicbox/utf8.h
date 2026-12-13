/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_UTF8_H
#define ENIGMA_MAGICBOX_UTF8_H
#include <string>
namespace MagicBox
{
inline std::string repairUTF8(const char *text, int length)
{
	std::string output;
	if (!text || length <= 0)
		return output;
	for (int at = 0; at < length;)
	{
		const auto lead = static_cast<unsigned char>(text[at]);
		if (lead < 0x80)
		{
			output += text[at++];
			continue;
		}
		const int size = lead >= 0xc2 && lead <= 0xdf	? 2
						 : lead >= 0xe0 && lead <= 0xef ? 3
						 : lead >= 0xf0 && lead <= 0xf4 ? 4
														: 0;
		if (!size)
		{
			++at;
			continue;
		}
		int prefix = 1;
		for (; prefix < size && at + prefix < length; ++prefix)
		{
			const auto next = static_cast<unsigned char>(text[at + prefix]);
			if (next < 0x80 || next > 0xbf)
				break;
			if (prefix == 1 && ((lead == 0xe0 && next < 0xa0) || (lead == 0xed && next > 0x9f) ||
								(lead == 0xf0 && next < 0x90) || (lead == 0xf4 && next > 0x8f)))
				break;
		}
		if (prefix == size)
		{
			output.append(text + at, size);
			at += size;
		}
		else
			at += prefix;
	}
	return output;
}
} // namespace MagicBox
#endif
