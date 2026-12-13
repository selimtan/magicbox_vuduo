/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <json-c/json.h>
#include <lib/magicbox/control.h>
#include <stdexcept>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

namespace MagicBox
{
namespace
{
const char *directory = "/tmp/magicbox-native-control";
void writeAtomic(const std::string &path, const std::string &data)
{
	std::string temporary = path + ".new";
	int fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
	if (fd < 0)
	{
		unlink(temporary.c_str());
		fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
	}
	if (fd < 0)
		throw std::runtime_error("Yerel denetim sonucu hazırlanamadı.");
	size_t done = 0;
	while (done < data.size())
	{
		ssize_t count = write(fd, data.data() + done, data.size() - done);
		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			break;
		done += count;
	}
	if (close(fd) < 0 || done != data.size() || rename(temporary.c_str(), path.c_str()) < 0)
	{
		unlink(temporary.c_str());
		throw std::runtime_error("Yerel denetim sonucu yazılamadı.");
	}
}
} // namespace
Control::Control(std::function<std::string(const std::string &)> handler) : m_handler(std::move(handler))
{
	if (mkdir(directory, 0700) < 0 && errno != EEXIST)
		throw std::runtime_error("Yerel denetim dizini hazırlanamadı.");
	struct stat info
	{
	};
	if (lstat(directory, &info) < 0 || !S_ISDIR(info.st_mode) || info.st_uid != geteuid() ||
		(info.st_mode & 0777) != 0700)
		throw std::runtime_error("Yerel denetim dizini güvenli değil.");
	m_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (m_fd < 0 || inotify_add_watch(m_fd, directory, IN_CLOSE_WRITE) < 0)
	{
		if (m_fd >= 0)
			close(m_fd);
		throw std::runtime_error("Yerel denetim izleyicisi başlatılamadı.");
	}
	m_notifier = eSocketNotifier::create(eApp, m_fd, eSocketNotifier::Read);
	CONNECT(m_notifier->activated, Control::receive);
	writeAtomic(std::string(directory) + "/runtime.json",
				"{\"runtime\":\"cpp\",\"python_bridge\":false,\"pid\":" + std::to_string(getpid()) + "}\n");
}
Control::~Control()
{
	m_notifier = 0;
	if (m_fd >= 0)
		close(m_fd);
	for (const auto &name : {"runtime.json", "request.json", "result.json"})
		unlink((std::string(directory) + "/" + name).c_str());
	rmdir(directory);
}
void Control::receive(int)
{
	alignas(inotify_event) char events[4096];
	bool requested = false;
	const auto count = read(m_fd, events, sizeof(events));
	if (count <= 0)
		return;
	for (size_t at = 0; at + sizeof(inotify_event) <= static_cast<size_t>(count);)
	{
		auto event = reinterpret_cast<const inotify_event *>(events + at);
		if (event->len > static_cast<size_t>(count) - at - sizeof(inotify_event))
			break;
		if (event->len && (event->mask & IN_CLOSE_WRITE) && std::string(event->name) == "request.json")
			requested = true;
		at += sizeof(inotify_event) + event->len;
	}
	if (!requested)
		return;
	const auto request = std::string(directory) + "/request.json";
	int fd = open(request.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
	if (fd < 0)
		return;
	struct stat info
	{
	};
	char bytes[4097]{};
	const bool valid = fstat(fd, &info) == 0 && S_ISREG(info.st_mode) && info.st_uid == geteuid() &&
					   info.st_size > 0 && info.st_size <= 4096;
	const auto length = valid ? read(fd, bytes, static_cast<size_t>(info.st_size)) : -1;
	close(fd);
	if (!valid || length != info.st_size)
		return;
	json_object *root = json_tokener_parse(bytes);
	if (!root)
		return;
	json_object *id = nullptr;
	std::string nonce;
	if (json_object_object_get_ex(root, "request_id", &id) && json_object_is_type(id, json_type_string))
		nonce = json_object_get_string(id);
	json_object_put(root);
	if (nonce.size() != 32 || !std::all_of(nonce.begin(), nonce.end(), [](char c)
										   { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }))
		return;
	json_object *response = nullptr;
	try
	{
		response = json_tokener_parse(m_handler(bytes).c_str());
	}
	catch (const std::exception &)
	{
	}
	if (!response || !json_object_is_type(response, json_type_object))
	{
		if (response)
			json_object_put(response);
		response = json_object_new_object();
		json_object_object_add(response, "error", json_object_new_string("Yerel istek tamamlanamadı."));
	}
	json_object_object_add(response, "request_id", json_object_new_string(nonce.c_str()));
	try
	{
		writeAtomic(std::string(directory) + "/result.json",
					std::string(json_object_to_json_string_ext(response, JSON_C_TO_STRING_PLAIN)) + "\n");
	}
	catch (const std::exception &)
	{
	}
	json_object_put(response);
	unlink(request.c_str());
}
} // namespace MagicBox
