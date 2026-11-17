/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <algorithm>
#include <cerrno>
#include <curl/curl.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <json-c/json.h>
#include <lib/magicbox/curltransfer.h>
#include <lib/magicbox/images.h>
#include <memory>
#include <openssl/evp.h>
#include <sstream>
#include <stdexcept>
#include <sys/statvfs.h>
#include <unistd.h>

namespace MagicBox
{
namespace
{
std::string string(json_object *object, const char *key)
{
	json_object *value = nullptr;
	return object && json_object_object_get_ex(object, key, &value) &&
				   json_object_is_type(value, json_type_string)
			   ? json_object_get_string(value)
			   : "";
}
bool checksum(const std::string &value)
{
	return value.size() == 64 && std::all_of(value.begin(), value.end(), [](char c)
											 { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}
bool filename(const std::string &value)
{
	return !value.empty() && value.size() < 200 && value.size() > 4 &&
		   value.substr(value.size() - 4) == ".zip" && value[0] != '.' &&
		   std::all_of(value.begin(), value.end(),
					   [](unsigned char c)
					   {
						   return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
								  (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
					   });
}
std::string hexadecimal(const unsigned char *data, size_t length)
{
	std::ostringstream output;
	output << std::hex << std::setfill('0');
	for (size_t i = 0; i < length; ++i)
		output << std::setw(2) << static_cast<unsigned>(data[i]);
	return output.str();
}
struct Context
{
	int fd = -1;
	EVP_MD_CTX *hash = EVP_MD_CTX_new();
	std::uint64_t bytes = 0, expected = 0;
	std::atomic<unsigned> *progress = nullptr;
	~Context()
	{
		if (fd >= 0)
			close(fd);
		if (hash)
			EVP_MD_CTX_free(hash);
	}
};
} // namespace
bool trustedImageURL(const std::string &url)
{
	const std::string prefix = "https://45.87.174.241:8448/";
	return url.rfind(prefix, 0) == 0 && url.find_first_of("\r\n\t ") == std::string::npos &&
		   url.find('\0') == std::string::npos && url.size() < 2048;
}
std::vector<Image> parseImages(const std::string &catalog)
{
	if (catalog.size() > 1024 * 1024)
		throw std::runtime_error("İmaj listesi çok büyük.");
	std::unique_ptr<json_object, decltype(&json_object_put)> root(json_tokener_parse(catalog.c_str()),
																  json_object_put);
	if (!root || !json_object_is_type(root.get(), json_type_object))
		throw std::runtime_error("İmaj listesi geçersiz.");
	std::vector<Image> result;
	json_object_object_foreach(root.get(), category, rows)
	{
		(void)category;
		if (!json_object_is_type(rows, json_type_object))
			continue;
		json_object_object_foreach(rows, key, row)
		{
			(void)key;
			if (!json_object_is_type(row, json_type_object))
				continue;
			Image image;
			image.name = string(row, "name");
			image.url = string(row, "link");
			image.notes = string(row, "release_notes");
			image.sha256 = string(row, "sha256");
			image.filename = string(row, "filename");
			if (image.filename.empty() && filename(image.name))
				image.filename = image.name;
			if (image.name.empty() || image.name.size() > 256 || !trustedImageURL(image.url))
				continue;
			json_object *bytes = nullptr;
			if (json_object_object_get_ex(row, "bytes", &bytes) &&
				json_object_is_type(bytes, json_type_int) && json_object_get_int64(bytes) > 0)
				image.bytes = json_object_get_int64(bytes);
			image.compatible = string(row, "machine") == "vuduo" && string(row, "runtime") == "cpp" &&
							   checksum(image.sha256) && filename(image.filename) && image.bytes > 0 &&
							   image.bytes <= 512 * 1024 * 1024;
			if (image.notes.size() > 8192)
				image.notes.resize(8192);
			result.push_back(std::move(image));
			if (result.size() >= 128)
				return result;
		}
	}
	return result;
}
std::string fileSHA256(const std::string &path)
{
	std::ifstream input(path, std::ios::binary);
	if (!input)
		throw std::runtime_error("Dosya okunamadı.");
	std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> hash(EVP_MD_CTX_new(), EVP_MD_CTX_free);
	if (!hash || EVP_DigestInit_ex(hash.get(), EVP_sha256(), nullptr) != 1)
		throw std::runtime_error("Dosya özeti başlatılamadı.");
	char bytes[65536];
	while (input)
	{
		input.read(bytes, sizeof(bytes));
		if (input.gcount() > 0 && EVP_DigestUpdate(hash.get(), bytes, input.gcount()) != 1)
			throw std::runtime_error("Dosya özeti hesaplanamadı.");
	}
	if (input.bad())
		throw std::runtime_error("Dosya okunamadı.");
	unsigned char digest[EVP_MAX_MD_SIZE];
	unsigned size = 0;
	if (EVP_DigestFinal_ex(hash.get(), digest, &size) != 1)
		throw std::runtime_error("Dosya özeti hesaplanamadı.");
	return hexadecimal(digest, size);
}
ImageDownload::ImageDownload() : m_pump(eApp, 1)
{
	CONNECT(m_pump.recv_msg, ImageDownload::receive);
}
ImageDownload::~ImageDownload()
{
	m_stop = true;
	if (m_worker.joinable())
		m_worker.join();
}
bool ImageDownload::start(Image image, const std::string &directory, std::function<void(Result)> completed)
{
	if (!image.compatible || !trustedImageURL(image.url) || !checksum(image.sha256) ||
		!filename(image.filename) || !image.bytes || image.bytes > 512 * 1024 * 1024)
		return false;
	if (m_busy.exchange(true))
		return false;
	if (m_worker.joinable())
		m_worker.join();
	m_stop = false;
	m_downloaded = 0;
	m_completed = std::move(completed);
	m_worker = std::thread(
		[this, image = std::move(image), directory]()
		{
			Result result;
			std::string temporary;
			try
			{
				std::filesystem::path base = std::filesystem::canonical(directory);
				if (base.string().rfind("/media/", 0) != 0)
					throw std::runtime_error("İmaj için mevcut bir medya diski seçin.");
				struct statvfs disk
				{
				};
				if (statvfs(base.c_str(), &disk) < 0 || (disk.f_flag & ST_RDONLY) ||
					static_cast<unsigned long long>(disk.f_bavail) * disk.f_frsize <
						image.bytes + 16 * 1024 * 1024)
					throw std::runtime_error("Seçili diskte yeterli yazılabilir alan yok.");
				const auto parent = base;
				base /= "magicbox-images";
				std::filesystem::create_directory(base);
				if (std::filesystem::is_symlink(base) ||
					std::filesystem::canonical(base).parent_path() != parent)
					throw std::runtime_error("İmaj klasörü güvenli değil.");
				const auto destination = (base / image.filename).string();
				if (std::filesystem::is_symlink(destination))
					throw std::runtime_error("İmaj hedefi normal bir dosya değil.");
				if (std::filesystem::exists(destination))
				{
					if (!std::filesystem::is_regular_file(destination) ||
						fileSHA256(destination) != image.sha256)
						throw std::runtime_error("Aynı adlı farklı bir dosya var; mevcut dosya korundu.");
					result.passed = true;
					result.path = destination;
				}
				else
				{
					Context context;
					context.expected = image.bytes;
					context.progress = &m_downloaded;
					if (!context.hash || EVP_DigestInit_ex(context.hash, EVP_sha256(), nullptr) != 1)
						throw std::runtime_error("Dosya özeti başlatılamadı.");
					std::string pattern = destination + ".part-XXXXXX";
					std::vector<char> name(pattern.begin(), pattern.end());
					name.push_back(0);
					context.fd = mkstemp(name.data());
					if (context.fd < 0)
						throw std::runtime_error("İmaj dosyası hazırlanamadı.");
					temporary = name.data();
					fcntl(context.fd, F_SETFD, FD_CLOEXEC);
					std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(),
																			 curl_easy_cleanup);
					if (!curl)
						throw std::runtime_error("İndirme başlatılamadı.");
					curl_easy_setopt(curl.get(), CURLOPT_URL, image.url.c_str());
					curl_easy_setopt(curl.get(), CURLOPT_CAINFO,
									 "/usr/share/ca-certificates/magicbox/updates.crt");
					curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 0L);
					curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
					curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 5L);
					curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 1800L);
					curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
					curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
					curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &m_stop);
					curl_easy_setopt(
						curl.get(), CURLOPT_XFERINFOFUNCTION,
						+[](void *value, curl_off_t, curl_off_t, curl_off_t, curl_off_t) -> int
						{ return *static_cast<std::atomic<bool> *>(value); });
					curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &context);
					curl_easy_setopt(
						curl.get(), CURLOPT_WRITEFUNCTION,
						+[](char *bytes, size_t a, size_t b, void *value) -> size_t
						{
							auto &context = *static_cast<Context *>(value);
							const size_t size = a * b;
							if (size > context.expected - context.bytes)
								return 0;
							size_t done = 0;
							while (done < size)
							{
								const auto count = write(context.fd, bytes + done, size - done);
								if (count < 0 && errno == EINTR)
									continue;
								if (count <= 0)
									return 0;
								done += count;
							}
							if (EVP_DigestUpdate(context.hash, bytes, size) != 1)
								return 0;
							context.bytes += size;
							*context.progress = context.bytes;
							return size;
						});
					const auto code = performCancellable(curl.get(), m_stop);
					long status = 0;
					curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
					if (m_stop)
						throw std::runtime_error("İndirme iptal edildi.");
					if (code != CURLE_OK || status != 200 || context.bytes != image.bytes)
						throw std::runtime_error("İmaj indirmesi tamamlanamadı.");
					unsigned char digest[EVP_MAX_MD_SIZE];
					unsigned size = 0;
					if (EVP_DigestFinal_ex(context.hash, digest, &size) != 1 ||
						hexadecimal(digest, size) != image.sha256)
						throw std::runtime_error("İmaj doğrulanamadı; indirilen dosya kullanılmadı.");
					if (fsync(context.fd) < 0 || std::filesystem::exists(destination) ||
						rename(temporary.c_str(), destination.c_str()) < 0)
						throw std::runtime_error("İmaj dosyası kaydedilemedi.");
					temporary.clear();
					result.passed = true;
					result.path = destination;
				}
			}
			catch (const std::exception &error)
			{
				result.error = error.what();
			}
			if (!temporary.empty())
				unlink(temporary.c_str());
			{
				std::lock_guard<std::mutex> guard(m_mutex);
				m_result = std::move(result);
			}
			m_pump.send(1);
		});
	return true;
}
void ImageDownload::receive(const int &)
{
	if (m_worker.joinable())
		m_worker.join();
	Result result;
	{
		std::lock_guard<std::mutex> guard(m_mutex);
		result = std::move(m_result);
	}
	m_busy = false;
	auto completed = std::move(m_completed);
	m_completed = {};
	if (completed)
		completed(std::move(result));
}
} // namespace MagicBox
