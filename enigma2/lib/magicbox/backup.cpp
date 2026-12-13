/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <algorithm>
#include <array>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <json-c/json.h>
#include <lib/magicbox/backup.h>
#include <lib/magicbox/config.h>
#include <memory>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdexcept>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <vector>

namespace MagicBox
{
namespace
{
constexpr size_t limit = 16 * 1024 * 1024;
const std::string signature = "MAGICBOX-NATIVE-BACKUP-1\n";
std::string read(const std::filesystem::path &file, size_t maximum = limit)
{
	if (std::filesystem::is_symlink(file) || !std::filesystem::is_regular_file(file) ||
		std::filesystem::file_size(file) > maximum)
		throw std::runtime_error("Yedek dosyası okunamadı.");
	std::ifstream input(file, std::ios::binary);
	std::string data((std::istreambuf_iterator<char>(input)), {});
	if (input.bad() || data.size() > maximum)
		throw std::runtime_error("Yedek dosyası okunamadı.");
	return data;
}
std::string hex(const std::string &value)
{
	const char *digits = "0123456789abcdef";
	std::string result;
	result.reserve(value.size() * 2);
	for (unsigned char c : value)
	{
		result += digits[c >> 4];
		result += digits[c & 15];
	}
	return result;
}
std::string unhex(const std::string &value)
{
	if (value.size() % 2)
		throw std::runtime_error("Yedek içeriği geçersiz.");
	auto nibble = [](char c)
	{
		if (c >= '0' && c <= '9')
			return c - '0';
		if (c >= 'a' && c <= 'f')
			return c - 'a' + 10;
		throw std::runtime_error("Yedek içeriği geçersiz.");
	};
	std::string result;
	result.reserve(value.size() / 2);
	for (size_t i = 0; i < value.size(); i += 2)
		result += static_cast<char>((nibble(value[i]) << 4) | nibble(value[i + 1]));
	return result;
}
std::string crypt(const std::string &data, const std::string &password, bool encrypt)
{
	if (password.size() < 6 || password.size() > 256)
		throw std::runtime_error("Yedek parolası en az 6 karakter olmalı.");
	std::array<unsigned char, 16> salt{}, tag{};
	std::array<unsigned char, 12> nonce{};
	std::array<unsigned char, 32> key{};
	std::string input = data;
	if (encrypt)
	{
		if (RAND_bytes(salt.data(), salt.size()) != 1 || RAND_bytes(nonce.data(), nonce.size()) != 1)
			throw std::runtime_error("Yedek şifrelemesi başlatılamadı.");
	}
	else
	{
		if (data.size() < signature.size() + salt.size() + nonce.size() + tag.size() ||
			data.compare(0, signature.size(), signature))
			throw std::runtime_error("Bu dosya Magic Box C++ ayar yedeği değil.");
		size_t offset = signature.size();
		std::copy_n(reinterpret_cast<const unsigned char *>(data.data() + offset), salt.size(), salt.begin());
		offset += salt.size();
		std::copy_n(reinterpret_cast<const unsigned char *>(data.data() + offset), nonce.size(),
					nonce.begin());
		offset += nonce.size();
		std::copy_n(reinterpret_cast<const unsigned char *>(data.data() + offset), tag.size(), tag.begin());
		offset += tag.size();
		input = data.substr(offset);
	}
	if (PKCS5_PBKDF2_HMAC(password.data(), password.size(), salt.data(), salt.size(), 150000, EVP_sha256(),
						  key.size(), key.data()) != 1)
		throw std::runtime_error("Yedek anahtarı oluşturulamadı.");
	std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> context(EVP_CIPHER_CTX_new(),
																			EVP_CIPHER_CTX_free);
	if (!context || EVP_CipherInit_ex(context.get(), EVP_aes_256_gcm(), nullptr, key.data(), nonce.data(),
									  encrypt ? 1 : 0) != 1)
		throw std::runtime_error("Yedek şifrelemesi başlatılamadı.");
	OPENSSL_cleanse(key.data(), key.size());
	std::string output(input.size() + 32, '\0');
	int count = 0, tail = 0;
	if (EVP_CipherUpdate(context.get(), reinterpret_cast<unsigned char *>(output.data()), &count,
						 reinterpret_cast<const unsigned char *>(input.data()), input.size()) != 1)
		throw std::runtime_error("Yedek işlenemedi.");
	if (!encrypt && EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_SET_TAG, tag.size(), tag.data()) != 1)
		throw std::runtime_error("Yedek doğrulanamadı.");
	if (EVP_CipherFinal_ex(context.get(), reinterpret_cast<unsigned char *>(output.data()) + count, &tail) !=
		1)
		throw std::runtime_error("Parola yanlış veya yedek bozulmuş. Ayarlar değiştirilmedi.");
	output.resize(count + tail);
	if (encrypt)
	{
		if (EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_GET_TAG, tag.size(), tag.data()) != 1)
			throw std::runtime_error("Yedek doğrulanamadı.");
		return signature + std::string(reinterpret_cast<char *>(salt.data()), salt.size()) +
			   std::string(reinterpret_cast<char *>(nonce.data()), nonce.size()) +
			   std::string(reinterpret_cast<char *>(tag.data()), tag.size()) + output;
	}
	return output;
}
std::string field(json_object *object, const char *key)
{
	json_object *value = nullptr;
	if (!object || !json_object_is_type(object, json_type_object) ||
		!json_object_object_get_ex(object, key, &value) || !json_object_is_type(value, json_type_string))
		throw std::runtime_error("Yedek içeriği geçersiz.");
	return json_object_get_string(value);
}
void safeParents(const std::filesystem::path &root, const std::filesystem::path &relative)
{
	auto current = root;
	for (const auto &part : relative.parent_path())
	{
		current /= part;
		if (std::filesystem::is_symlink(current))
			throw std::runtime_error("Ayar yolu sembolik bağlantı olamaz.");
		if (!std::filesystem::exists(current))
		{
			std::filesystem::create_directory(current);
			chmod(current.c_str(), 0700);
		}
	}
}
} // namespace
bool backupEntryAllowed(const std::string &name)
{
	const std::filesystem::path path(name);
	if (name.empty() || name.size() > 256 || path.is_absolute() || path.lexically_normal() != path)
		return false;
	for (const auto &part : path)
		if (part == ".." || part == "." || part.empty())
			return false;
	if (name == "settings" || name == "lamedb" || name == "lamedb5" || name == "timers.xml" ||
		name == "blacklist" || name == "whitelist" || name == "bouquets.tv" || name == "bouquets.radio")
		return true;
	if (!path.has_parent_path() && name.rfind("userbouquet.", 0) == 0 &&
		(path.extension() == ".tv" || path.extension() == ".radio"))
		return true;
	return name == "magicbox-iptv/account.json" || name == "magicbox-nostalji/account.json" ||
		   name == "magicbox-favorites/favorites.json" || name == "magicbox-media/resume.json" ||
		   name == "magicbox-tkgs/options.json";
}
std::string createBackup(const std::string &directory, const std::string &password, const std::string &root)
{
	const auto base = std::filesystem::canonical(directory);
	if (base == "/" || base == std::filesystem::canonical(root))
		throw std::runtime_error("Yedek için bir medya diski seçin.");
	std::unique_ptr<json_object, decltype(&json_object_put)> document(json_object_new_object(),
																	  json_object_put);
	auto files = json_object_new_array();
	json_object_object_add(document.get(), "format", json_object_new_string("magicbox-native-settings-1"));
	json_object_object_add(document.get(), "files", files);
	size_t total = 0;
	for (const auto &file : std::filesystem::recursive_directory_iterator(root))
	{
		const auto name = file.path().lexically_relative(root).generic_string();
		if (!backupEntryAllowed(name) || file.is_symlink() || !file.is_regular_file())
			continue;
		const auto data = read(file.path(), 4 * 1024 * 1024);
		total += data.size();
		if (total > limit / 2)
			throw std::runtime_error("Ayar yedeği çok büyük.");
		auto row = json_object_new_object();
		json_object_object_add(row, "path", json_object_new_string(name.c_str()));
		json_object_object_add(row, "data", json_object_new_string(hex(data).c_str()));
		json_object_array_add(files, row);
		if (json_object_array_length(files) > 512)
			throw std::runtime_error("Yedekteki dosya sayısı çok fazla.");
	}
	if (!json_object_array_length(files))
		throw std::runtime_error("Yedeklenecek ayar bulunamadı.");
	const char *payload = json_object_to_json_string_ext(document.get(), JSON_C_TO_STRING_PLAIN);
	if (std::strlen(payload) > limit - 128)
		throw std::runtime_error("Ayar yedeği çok büyük.");
	const auto encrypted = crypt(payload, password, true);
	const auto folder = base / "magicbox-backups";
	std::filesystem::create_directory(folder);
	if (std::filesystem::is_symlink(folder))
		throw std::runtime_error("Yedek klasörü geçersiz.");
	chmod(folder.c_str(), 0700);
	char stamp[32];
	time_t now = time(nullptr);
	tm clock{};
	localtime_r(&now, &clock);
	strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &clock);
	auto path = folder / ("magicbox-" + std::string(stamp) + ".mbx");
	if (std::filesystem::exists(path))
		throw std::runtime_error("Aynı adlı yedek var; biraz sonra yeniden deneyin.");
	writeFileAtomic(path.string(), encrypted, 0600);
	return path.string();
}
void restoreBackup(const std::string &path, const std::string &password, const std::string &root)
{
	const auto plaintext = crypt(read(path), password, false);
	std::unique_ptr<json_object, decltype(&json_object_put)> document(json_tokener_parse(plaintext.c_str()),
																	  json_object_put);
	json_object *files = nullptr;
	if (!document || field(document.get(), "format") != "magicbox-native-settings-1" ||
		!json_object_object_get_ex(document.get(), "files", &files) ||
		!json_object_is_type(files, json_type_array) || json_object_array_length(files) > 512)
		throw std::runtime_error("Yedek içeriği geçersiz.");
	struct Change
	{
		std::filesystem::path path;
		std::string data, previous;
		bool existed;
	};
	std::vector<Change> changes;
	std::vector<std::string> names;
	size_t total = 0, previousBytes = 0;
	for (size_t i = 0; i < json_object_array_length(files); ++i)
	{
		auto row = json_object_array_get_idx(files, i);
		const auto name = field(row, "path");
		if (!backupEntryAllowed(name) || std::find(names.begin(), names.end(), name) != names.end())
			throw std::runtime_error("Yedekte geçersiz veya tekrarlı ayar yolu var.");
		names.push_back(name);
		const auto data = unhex(field(row, "data"));
		total += data.size();
		if (data.size() > 4 * 1024 * 1024 || total > limit / 2)
			throw std::runtime_error("Yedek içeriği çok büyük.");
		const auto destination = std::filesystem::path(root) / name;
		safeParents(root, name);
		if (std::filesystem::is_symlink(destination))
			throw std::runtime_error("Ayar dosyası sembolik bağlantı olamaz.");
		const bool exists = std::filesystem::exists(destination);
		auto previous = exists ? read(destination, 4 * 1024 * 1024) : "";
		previousBytes += previous.size();
		if (previousBytes > limit / 2)
			throw std::runtime_error("Mevcut ayarların geri dönüş kopyası çok büyük.");
		changes.push_back({destination, data, std::move(previous), exists});
	}
	if (changes.empty())
		throw std::runtime_error("Yedekte geri yüklenecek ayar yok.");
	struct statvfs disk
	{
	};
	if (statvfs(root.c_str(), &disk) < 0 || (disk.f_flag & ST_RDONLY) ||
		static_cast<unsigned long long>(disk.f_bavail) * disk.f_frsize < total + previousBytes + 512 * 1024)
		throw std::runtime_error("Ayarları güvenle geri yüklemek için yeterli yazılabilir alan yok.");
	size_t applied = 0;
	try
	{
		for (const auto &change : changes)
		{
			writeFileAtomic(change.path.string(), change.data, 0600);
			++applied;
		}
	}
	catch (...)
	{
		while (applied)
		{
			const auto &change = changes[--applied];
			if (change.existed)
				writeFileAtomic(change.path.string(), change.previous, 0600);
			else
				unlink(change.path.c_str());
		}
		throw;
	}
}
} // namespace MagicBox
