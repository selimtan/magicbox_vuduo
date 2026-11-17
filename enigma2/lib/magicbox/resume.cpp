/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <filesystem>
#include <fstream>
#include <json-c/json.h>
#include <lib/magicbox/config.h>
#include <lib/magicbox/resume.h>
#include <memory>
#include <openssl/sha.h>
#include <stdexcept>
#include <sys/stat.h>
namespace MagicBox
{
namespace
{
using Object = std::unique_ptr<json_object, decltype(&json_object_put)>;
std::string key(const std::string &path)
{
	unsigned char digest[SHA256_DIGEST_LENGTH];
	SHA256(reinterpret_cast<const unsigned char *>(path.data()), path.size(), digest);
	const char *hex = "0123456789abcdef";
	std::string result;
	for (unsigned char c : digest)
	{
		result += hex[c >> 4];
		result += hex[c & 15];
	}
	return result;
}
Object load(const std::string &root)
{
	std::ifstream input(root + "/resume.json");
	std::string text;
	char bytes[4096];
	while (input && text.size() <= 65536)
	{
		input.read(bytes, sizeof(bytes));
		text.append(bytes, input.gcount());
	}
	Object result(text.size() <= 65536 ? json_tokener_parse(text.c_str()) : nullptr, json_object_put);
	if (!result || !json_object_is_type(result.get(), json_type_object))
		result.reset(json_object_new_object());
	return result;
}
} // namespace
std::int64_t resumePosition(const std::string &media, const std::string &root)
{
	if (media.empty() || media[0] != '/')
		return 0;
	auto saved = load(root);
	json_object *row = nullptr;
	if (json_object_object_get_ex(saved.get(), key(media).c_str(), &row) &&
		json_object_is_type(row, json_type_int))
		return std::max<std::int64_t>(0, json_object_get_int64(row));
	// Read the last-position marker of existing EMC/Enigma2 cue sheets.
	std::ifstream cuts(media + ".cuts", std::ios::binary);
	unsigned char record[12];
	std::int64_t position = 0;
	int count = 0;
	while (cuts.read(reinterpret_cast<char *>(record), sizeof(record)) && ++count <= 65536)
	{
		std::uint64_t value = 0;
		for (int i = 0; i < 8; ++i)
			value = (value << 8) | record[i];
		if (record[8] == 0 && record[9] == 0 && record[10] == 0 && record[11] == 3 &&
			value <= static_cast<std::uint64_t>(INT64_MAX))
			position = value;
	}
	return position;
}
void saveResume(const std::string &media, std::int64_t position, std::int64_t length, const std::string &root)
{
	if (media.empty() || media[0] != '/' || position < 0)
		return;
	if (std::filesystem::is_symlink(root))
		throw std::runtime_error("Medya devam klasörü geçersiz.");
	std::filesystem::create_directories(root);
	chmod(root.c_str(), 0700);
	auto saved = load(root);
	if (position < 30 * 90000LL || (length > 0 && position >= length - 60 * 90000LL))
		position = 0;
	json_object_object_add(saved.get(), key(media).c_str(), json_object_new_int64(position));
	while (json_object_object_length(saved.get()) > 128)
	{
		std::string first;
		json_object_object_foreach(saved.get(), name, value)
		{
			(void)value;
			first = name;
			break;
		}
		json_object_object_del(saved.get(), first.c_str());
	}
	writeFileAtomic(root + "/resume.json",
					json_object_to_json_string_ext(saved.get(), JSON_C_TO_STRING_PLAIN), 0600);
}
} // namespace MagicBox
