/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <lib/magicbox/config.h>
#include <stdexcept>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace MagicBox
{
namespace
{
std::vector<std::string> lines(const std::string &path)
{
	std::ifstream input(path);
	std::vector<std::string> result;
	if (!input && access(path.c_str(), F_OK) == 0)
		throw std::runtime_error("Ayar dosyası okunamadı.");
	std::string line;
	while (std::getline(input, line))
	{
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		result.push_back(line);
	}
	if (input.bad())
		throw std::runtime_error("Ayar dosyası okunamadı.");
	return result;
}
std::string keyOf(const std::string &line)
{
	const auto at = line.find('=');
	return at == std::string::npos || line.rfind("config.", 0) != 0 ? "" : line.substr(0, at);
}
void validate(const std::string &key, const std::string &value)
{
	if (key.rfind("config.", 0) != 0 ||
		!std::all_of(key.begin(), key.end(),
					 [](unsigned char c)
					 {
						 return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
								c == '_' || c == '.';
					 }) ||
		value.find_first_of("\r\n") != std::string::npos || value.find('\0') != std::string::npos)
		throw std::runtime_error("Ayar anahtarı veya değeri geçersiz.");
}
struct File
{
	int fd;
	explicit File(int value) : fd(value) {}
	~File()
	{
		if (fd >= 0)
			close(fd);
	}
};
} // namespace
Settings::Settings(std::string path) : m_path(std::move(path))
{
	reload();
}
void writeFileAtomic(const std::string &path, const std::string &data, unsigned mode)
{
	struct stat before
	{
	};
	if (lstat(path.c_str(), &before) == 0)
	{
		if (!S_ISREG(before.st_mode))
			throw std::runtime_error("Hedef normal bir dosya değil.");
		mode = before.st_mode & 0777;
	}
	std::string pattern = path + ".native-XXXXXX";
	std::vector<char> name(pattern.begin(), pattern.end());
	name.push_back(0);
	File output(mkstemp(name.data()));
	if (output.fd < 0)
		throw std::runtime_error("Dosya hazırlanamadı.");
	try
	{
		if (fchmod(output.fd, mode) < 0)
			throw std::runtime_error("Dosya izinleri ayarlanamadı.");
		size_t done = 0;
		while (done < data.size())
		{
			const auto count = write(output.fd, data.data() + done, data.size() - done);
			if (count < 0 && errno == EINTR)
				continue;
			if (count <= 0)
				throw std::runtime_error("Dosya yazılamadı.");
			done += count;
		}
		if (fsync(output.fd) < 0 || rename(name.data(), path.c_str()) < 0)
			throw std::runtime_error("Dosya kaydedilemedi.");
		const auto at = path.find_last_of('/');
		File directory(open((at == std::string::npos ? "." : path.substr(0, at)).c_str(),
							O_RDONLY | O_DIRECTORY | O_CLOEXEC));
		if (directory.fd >= 0)
			fsync(directory.fd);
	}
	catch (...)
	{
		unlink(name.data());
		throw;
	}
}
void Settings::reload()
{
	std::lock_guard<std::mutex> guard(m_mutex);
	m_values.clear();
	for (const auto &line : lines(m_path))
	{
		auto key = keyOf(line);
		if (!key.empty())
			m_values[key] = line.substr(key.size() + 1);
	}
}
std::string Settings::get(const std::string &key, const std::string &fallback) const
{
	std::lock_guard<std::mutex> guard(m_mutex);
	auto found = m_values.find(key);
	return found == m_values.end() ? fallback : found->second;
}
int Settings::integer(const std::string &key, int fallback) const
{
	auto value = get(key);
	if (value.empty())
		return fallback;
	char *end = nullptr;
	errno = 0;
	const long number = std::strtol(value.c_str(), &end, 10);
	return errno || !end || *end || number < INT_MIN || number > INT_MAX ? fallback
																		 : static_cast<int>(number);
}
bool Settings::boolean(const std::string &key, bool fallback) const
{
	auto value = get(key);
	return value == "True" || value == "true"	  ? true
		   : value == "False" || value == "false" ? false
												  : fallback;
}
void Settings::update(const std::map<std::string, std::string> &changes)
{
	for (const auto &row : changes)
		validate(row.first, row.second);
	if (changes.empty())
		return;
	std::lock_guard<std::mutex> guard(m_mutex);
	File lock(open((m_path + ".magicbox-lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600));
	if (lock.fd < 0 || flock(lock.fd, LOCK_EX) < 0)
		throw std::runtime_error("Ayar dosyası kilitlenemedi.");
	auto previous = lines(m_path);
	std::map<std::string, std::string> pending = changes;
	std::string data;
	for (const auto &line : previous)
	{
		auto key = keyOf(line);
		auto change = changes.find(key);
		if (change == changes.end())
			data += line + "\n";
		else if (pending.erase(key))
			data += key + "=" + change->second + "\n";
	}
	for (const auto &row : pending)
		data += row.first + "=" + row.second + "\n";
	std::string temporary = m_path + ".magicbox-XXXXXX";
	std::vector<char> name(temporary.begin(), temporary.end());
	name.push_back(0);
	File output(mkstemp(name.data()));
	if (output.fd < 0)
		throw std::runtime_error("Ayar dosyası hazırlanamadı.");
	try
	{
		struct stat current
		{
		};
		if (lstat(m_path.c_str(), &current) == 0)
		{
			if (!S_ISREG(current.st_mode))
				throw std::runtime_error("Ayar dosyası normal bir dosya değil.");
			if (fchmod(output.fd, current.st_mode & 0777) < 0)
				throw std::runtime_error("Ayar dosyası izinleri korunamadı.");
		}
		size_t done = 0;
		while (done < data.size())
		{
			ssize_t count = write(output.fd, data.data() + done, data.size() - done);
			if (count < 0 && errno == EINTR)
				continue;
			if (count <= 0)
				throw std::runtime_error("Ayar dosyası yazılamadı.");
			done += count;
		}
		if (fsync(output.fd) < 0 || rename(name.data(), m_path.c_str()) < 0)
			throw std::runtime_error("Ayar dosyası kaydedilemedi.");
		const auto at = m_path.find_last_of('/');
		File parent(open((at == std::string::npos ? "." : m_path.substr(0, at)).c_str(),
						 O_RDONLY | O_DIRECTORY | O_CLOEXEC));
		if (parent.fd >= 0)
			fsync(parent.fd);
	}
	catch (...)
	{
		unlink(name.data());
		throw;
	}
	m_values.clear();
	for (const auto &line : lines(m_path))
	{
		auto key = keyOf(line);
		if (!key.empty())
			m_values[key] = line.substr(key.size() + 1);
	}
}
} // namespace MagicBox
