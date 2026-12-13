/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_KEYBOARD_H
#define ENIGMA_MAGICBOX_KEYBOARD_H
#include <string>
namespace MagicBox
{
inline std::string keyboardCharacters(bool upper)
{
	return std::string(upper ? "ABCDEFGHIJKLMNOPQRSTUVWXYZÇĞİÖŞÜ" : "abcdefghijklmnopqrstuvwxyzçğıöşü") +
		   "0123456789" + R"mb( !"#$%&'()*+,-./:;<=>?@[\]^_`{|}~)mb";
}
} // namespace MagicBox
#endif
