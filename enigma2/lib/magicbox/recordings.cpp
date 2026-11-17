/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <filesystem>
#include <lib/magicbox/config.h>
#include <lib/magicbox/recordings.h>
#include <lib/magicbox/schedule.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <stdexcept>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace MagicBox
{
namespace
{
std::string property(xmlNode *node, const char *name, const std::string &fallback = "")
{
	xmlChar *value = xmlGetProp(node, BAD_CAST name);
	if (!value)
		return fallback;
	std::string result(reinterpret_cast<const char *>(value));
	xmlFree(value);
	return result;
}
long number(xmlNode *node, const char *name, long fallback = 0)
{
	const auto value = property(node, name);
	if (value.empty())
		return fallback;
	char *end = nullptr;
	errno = 0;
	const long result = strtol(value.c_str(), &end, 10);
	return errno || !end || *end ? fallback : result;
}
void put(xmlNode *node, const char *key, const std::string &value)
{
	xmlSetProp(node, BAD_CAST key, BAD_CAST value.c_str());
}
} // namespace
struct Recordings::State
{
	eNavigation *navigation;
	Settings &settings;
	std::string path = "/etc/enigma2/timers.xml";
	xmlDoc *document = nullptr;
	std::vector<xmlNode *> nodes;
	struct Active
	{
		ePtr<iRecordableService> service;
		ePtr<eConnection> connection;
		std::string filename;
	};
	std::map<xmlNode *, Active> active;
	ePtr<eTimer> timer = eTimer::create(eApp);
	explicit State(eNavigation *nav, Settings &config) : navigation(nav), settings(config)
	{
		if (access(path.c_str(), F_OK) == 0)
			document = xmlReadFile(path.c_str(), nullptr, XML_PARSE_NONET | XML_PARSE_NOBLANKS);
		else
		{
			document = xmlNewDoc(BAD_CAST "1.0");
			xmlDocSetRootElement(document, xmlNewNode(nullptr, BAD_CAST "timers"));
		}
		if (!document || !xmlDocGetRootElement(document) ||
			xmlStrcmp(xmlDocGetRootElement(document)->name, BAD_CAST "timers"))
		{
			if (document)
				xmlFreeDoc(document);
			document = nullptr;
			throw std::runtime_error("Kayıt zamanlayıcıları okunamadı; mevcut dosya korundu.");
		}
		refresh();
	}
	~State()
	{
		timer->stop();
		for (auto &row : active)
		{
			row.second.connection = 0;
			navigation->stopRecordService(row.second.service);
		}
		if (document)
			xmlFreeDoc(document);
	}
	void refresh()
	{
		nodes.clear();
		for (auto node = xmlDocGetRootElement(document)->children; node; node = node->next)
			if (node->type == XML_ELEMENT_NODE && !xmlStrcmp(node->name, BAD_CAST "timer"))
				nodes.push_back(node);
	}
	Timer value(xmlNode *node) const
	{
		Timer timer;
		timer.name = property(node, "name", "Kayıt");
		timer.reference = property(node, "serviceref");
		timer.directory =
			property(node, "location", settings.get("config.usage.default_path", "/media/hdd/movie"));
		timer.begin = number(node, "begin");
		timer.end = number(node, "end");
		timer.repeated = number(node, "repeated");
		timer.disabled = number(node, "disabled") != 0;
		timer.justplay = number(node, "justplay") != 0;
		timer.active = active.count(node);
		return timer;
	}
	void save()
	{
		xmlChar *data = nullptr;
		int size = 0;
		xmlDocDumpFormatMemoryEnc(document, &data, &size, "UTF-8", 1);
		if (!data || size < 0)
			throw std::runtime_error("Kayıt zamanlayıcısı hazırlanamadı.");
		std::string pattern = path + ".native-XXXXXX";
		std::vector<char> temporary(pattern.begin(), pattern.end());
		temporary.push_back(0);
		int fd = mkstemp(temporary.data());
		if (fd < 0)
		{
			xmlFree(data);
			throw std::runtime_error("Kayıt zamanlayıcısı yazılamadı.");
		}
		fcntl(fd, F_SETFD, FD_CLOEXEC);
		size_t done = 0;
		while (done < static_cast<size_t>(size))
		{
			auto count = write(fd, data + done, size - done);
			if (count < 0 && errno == EINTR)
				continue;
			if (count <= 0)
				break;
			done += count;
		}
		xmlFree(data);
		bool okay = done == static_cast<size_t>(size) && fsync(fd) == 0;
		if (close(fd) < 0)
			okay = false;
		if (!okay || rename(temporary.data(), path.c_str()) < 0)
		{
			unlink(temporary.data());
			throw std::runtime_error("Kayıt zamanlayıcısı kaydedilemedi.");
		}
		int parent = open("/etc/enigma2", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
		if (parent >= 0)
		{
			fsync(parent);
			close(parent);
		}
	}
	void finish(xmlNode *node, time_t now)
	{
		auto timer = value(node);
		if (!timer.repeated)
		{
			put(node, "disabled", "1");
			return;
		}
		const auto next = nextRepeatedStart(timer.begin, now, timer.repeated);
		const auto duration = timer.end - timer.begin;
		if (next && duration > 0)
		{
			put(node, "begin", std::to_string(next));
			put(node, "end", std::to_string(next + duration));
		}
		else
			put(node, "disabled", "1");
	}
};
Recordings::Recordings(eNavigation *navigation, Settings &settings) : m(new State(navigation, settings))
{
	CONNECT(m->timer->timeout, Recordings::tick);
	m->timer->start(1000);
}
Recordings::~Recordings() = default;
std::vector<Recordings::Timer> Recordings::timers() const
{
	std::vector<Timer> result;
	for (auto node : m->nodes)
		result.push_back(m->value(node));
	return result;
}
bool Recordings::dueSoon(int seconds) const
{
	const auto now = time(nullptr);
	for (auto node : m->nodes)
	{
		auto row = m->value(node);
		if (!row.disabled && row.begin <= now + seconds && row.end > now)
			return true;
	}
	return false;
}
bool Recordings::growingFile(const std::string &path) const
{
	for (const auto &row : m->active)
		if (row.second.filename == path)
			return true;
	return false;
}
time_t Recordings::nextWakeup() const
{
	time_t result = 0;
	const auto now = time(nullptr);
	for (auto node : m->nodes)
	{
		auto row = m->value(node);
		if (!row.disabled && row.begin > now && (!result || row.begin < result))
			result = row.begin;
	}
	return result ? std::max(now + 60, result - 300) : 0;
}
void Recordings::recordNow(int minutes)
{
	if (minutes < 1 || minutes > 720)
		throw std::runtime_error("Kayıt süresi geçersiz.");
	eServiceReference reference;
	m->navigation->getCurrentServiceReference(reference);
	if (!reference)
		throw std::runtime_error("Önce kaydedilecek kanalı açın.");
	const auto directory = m->settings.get("config.usage.default_path", "/media/hdd/movie");
	if (directory.empty() || directory[0] != '/')
		throw std::runtime_error("Kayıt klasörü geçersiz.");
	std::filesystem::create_directories(directory);
	struct statvfs disk
	{
	};
	if (statvfs(directory.c_str(), &disk) < 0 || (disk.f_flag & ST_RDONLY) ||
		static_cast<unsigned long long>(disk.f_bavail) * disk.f_frsize < 64 * 1024 * 1024)
		throw std::runtime_error("Kayıt klasörü yazılabilir değil veya boş alan yetersiz.");
	auto node = xmlNewChild(xmlDocGetRootElement(m->document), nullptr, BAD_CAST "timer", nullptr);
	const auto now = time(nullptr);
	put(node, "name", reference.getName().empty() ? "Kayıt" : reference.getName());
	put(node, "serviceref", reference.toString());
	put(node, "begin", std::to_string(now));
	put(node, "end", std::to_string(now + minutes * 60));
	put(node, "repeated", "0");
	put(node, "disabled", "0");
	put(node, "justplay", "0");
	put(node, "location", directory);
	try
	{
		m->save();
	}
	catch (...)
	{
		xmlUnlinkNode(node);
		xmlFreeNode(node);
		throw;
	}
	m->refresh();
	tick();
	if (changed)
		changed();
}
void Recordings::stopOrRemove(size_t index)
{
	if (index >= m->nodes.size())
		throw std::runtime_error("Kayıt zamanlayıcısı bulunamadı.");
	auto node = m->nodes[index];
	auto active = m->active.find(node);
	if (active != m->active.end())
	{
		active->second.connection = 0;
		m->navigation->stopRecordService(active->second.service);
		m->active.erase(active);
		put(node, "disabled", "1");
		m->save();
	}
	else
	{
		xmlUnlinkNode(node);
		try
		{
			m->save();
		}
		catch (...)
		{
			xmlAddChild(xmlDocGetRootElement(m->document), node);
			m->refresh();
			throw;
		}
		xmlFreeNode(node);
		m->refresh();
	}
	if (changed)
		changed();
}
void Recordings::tick()
{
	const auto now = time(nullptr);
	bool dirty = false;
	for (auto node : m->nodes)
	{
		auto timer = m->value(node);
		if (timer.disabled)
			continue;
		if (timer.end <= now)
		{
			auto active = m->active.find(node);
			if (active != m->active.end())
			{
				active->second.connection = 0;
				m->navigation->stopRecordService(active->second.service);
				m->active.erase(active);
			}
			m->finish(node, now);
			dirty = true;
			continue;
		}
		if (timer.begin > now || timer.active)
			continue;
		eServiceReference reference(timer.reference);
		if (!reference)
		{
			put(node, "disabled", "1");
			dirty = true;
			continue;
		}
		if (timer.justplay)
		{
			m->navigation->playService(reference);
			m->finish(node, now);
			dirty = true;
			continue;
		}
		std::filesystem::path directory(timer.directory);
		std::error_code error;
		std::filesystem::create_directories(directory, error);
		struct statvfs disk
		{
		};
		if (error || statvfs(directory.c_str(), &disk) < 0 || (disk.f_flag & ST_RDONLY) ||
			static_cast<unsigned long long>(disk.f_bavail) * disk.f_frsize < 8 * 1024 * 1024)
		{
			put(node, "disabled", "1");
			dirty = true;
			continue;
		}
		const auto title = recordingTitle(timer.name);
		char stamp[32];
		tm time{};
		localtime_r(&timer.begin, &time);
		strftime(stamp, sizeof(stamp), "%Y%m%d %H%M%S", &time);
		std::string filename = (directory / (std::string(stamp) + " - " + title + ".ts")).string();
		int suffix = 0;
		while (std::filesystem::exists(filename, error) && !error)
			filename =
				(directory / (std::string(stamp) + " - " + title + "-" + std::to_string(++suffix) + ".ts"))
					.string();
		if (error)
		{
			put(node, "disabled", "1");
			dirty = true;
			continue;
		}
		ePtr<iRecordableService> service;
		if (m->navigation->recordService(reference, service) || !service ||
			service->prepare(filename.c_str(), timer.begin, timer.end, number(node, "eit", -1),
							 timer.name.c_str(), property(node, "description").c_str()) ||
			service->start())
		{
			if (service)
				m->navigation->stopRecordService(service);
			put(node, "disabled", "1");
			dirty = true;
			continue;
		}
		State::Active active;
		active.service = service;
		active.filename = filename;
		service->connectEvent(sigc::mem_fun(*this, &Recordings::event), active.connection);
		m->active[node] = active;
		if (changed)
			changed();
	}
	if (dirty)
	{
		try
		{
			m->save();
		}
		catch (const std::exception &)
		{
		}
		if (changed)
			changed();
	}
}
void Recordings::event(iRecordableService *service, int event)
{
	if (event != iRecordableService::evRecordFailed && event != iRecordableService::evRecordWriteError &&
		event != iRecordableService::evTuneFailed)
		return;
	for (auto row = m->active.begin(); row != m->active.end(); ++row)
		if (row->second.service == service)
		{
			auto node = row->first;
			row->second.connection = 0;
			m->navigation->stopRecordService(row->second.service);
			m->active.erase(row);
			put(node, "disabled", "1");
			try
			{
				m->save();
			}
			catch (const std::exception &)
			{
			}
			if (changed)
				changed();
			break;
		}
}
} // namespace MagicBox
