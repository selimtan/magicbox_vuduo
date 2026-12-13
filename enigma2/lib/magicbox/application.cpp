/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <algorithm>
#include <arpa/inet.h>
#include <chrono>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <ifaddrs.h>
#include <iomanip>
#include <json-c/json.h>
#include <lib/base/eenv.h>
#include <lib/driver/avswitch.h>
#include <lib/driver/rc.h>
#include <lib/dvb/db.h>
#include <lib/dvb/dvb.h>
#include <lib/dvb/dvbtime.h>
#include <lib/dvb/epgcache.h>
#include <lib/dvb/magicboxtkgs.h>
#include <lib/dvb/sec.h>
#include <lib/dvb/volume.h>
#include <lib/dvb_ci/dvbci_ui.h>
#include <lib/gdi/font.h>
#include <lib/gdi/epng.h>
#include <lib/gdi/gfont.h>
#include <lib/gdi/gmaindc.h>
#include <lib/gdi/lcd.h>
#include <lib/gui/emagicbox.h>
#include <lib/gui/emagicboxgame.h>
#include <lib/gui/emagicboxgamepad.h>
#include <lib/gui/emagicboxdrawing.h>
#include <lib/gui/emagicboxframe.h>
#include <lib/gui/emagicboximages.h>
#include <lib/gui/emagicboxpanel.h>
#include <lib/gui/esubtitle.h>
#include <lib/gui/evideo.h>
#include <lib/gui/ewidgetdesktop.h>
#include <lib/magicbox/application.h>
#include <lib/magicbox/backup.h>
#include <lib/magicbox/command.h>
#include <lib/magicbox/config.h>
#include <lib/magicbox/control.h>
#include <lib/magicbox/frontpanel.h>
#include <lib/magicbox/images.h>
#include <lib/magicbox/playback.h>
#include <lib/magicbox/recordings.h>
#include <lib/magicbox/resume.h>
#include <lib/nav/core.h>
#include <lib/service/event.h>
#include <lib/service/service.h>
#include <linux/input.h>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <unistd.h>

namespace
{
eMagicBoxApplication *instance = nullptr;
using Row = eMagicBoxPanel::Row;
using Step = MagicBox::PlaybackApproval::Step;
using PreviewClock = std::chrono::steady_clock;
constexpr int PreviewFrameMs = 40;
constexpr pts_t PreviewFramePts = PreviewFrameMs * 90;
constexpr int FrontPanelHoldMs = 1500;
constexpr int FrontPanelScrollMs = 320;
constexpr char GameScanlinesSetting[] = "config.magicbox.games.scanlines";
constexpr char GameFpsSetting[] = "config.magicbox.games.show_fps";
constexpr char GameLagSetting[] = "config.magicbox.games.show_input_lag";
constexpr char GameScart60Setting[] = "config.magicbox.games.scart_arcade_60hz";
constexpr char GameScart240pSetting[] = "config.magicbox.games.scart_240p";

// MBP1 stores individual JPEG frames from 25 FPS, preceded by their offset
// into the source MP4. Read only the next frame so browsing stays responsive.
struct GamePreviewMotion
{
	std::ifstream file;
	std::vector<unsigned char> buffer;
	unsigned first = 0, count = 0, next = 0;

	bool readWord(unsigned &value)
	{
		unsigned char bytes[4];
		if (!file.read(reinterpret_cast<char *>(bytes), sizeof(bytes)))
			return false;
		value = unsigned(bytes[0]) | unsigned(bytes[1]) << 8 |
				unsigned(bytes[2]) << 16 | unsigned(bytes[3]) << 24;
		return true;
	}

	bool open(const std::string &mp4)
	{
		auto path = std::filesystem::path(mp4).replace_extension(".mbpv");
		file.open(path, std::ios::binary);
		char magic[4];
		return file.read(magic, sizeof(magic)) && std::string_view(magic, sizeof(magic)) == "MBP1" &&
			readWord(first) && first <= 30 && readWord(count) && count > 0 && count <= 140;
	}

	ePtr<gPixmap> decode()
	{
		ePtr<gPixmap> frame;
		unsigned bytes;
		if (next >= count || !readWord(bytes) || bytes < 4 || bytes > 128 * 1024)
			return frame;
		buffer.resize(bytes);
		++next;
		if (file.read(reinterpret_cast<char *>(buffer.data()), bytes))
			loadJPGBuffer(frame, buffer.data(), buffer.size(), eSize(256, 192));
		return frame;
	}
};
std::string readText(const std::string &path)
{
	std::ifstream file(path);
	std::string text((std::istreambuf_iterator<char>(file)), {});
	while (!text.empty() && (text.back() == '\r' || text.back() == '\n'))
		text.pop_back();
	return text;
}
bool writeProc(const std::string &path, const std::string &value)
{
	std::ofstream file(path);
	file << value;
	file.flush();
	return static_cast<bool>(file);
}
void setScartOutput(const std::string &mode, const std::string &aspect, bool rgb)
{
	const bool scart = MagicBoxDrawing::isScartMode(mode);
	if (scart) {
		writeProc("/proc/stb/video/videomode_50hz", mode);
		writeProc("/proc/stb/video/videomode_60hz", mode);
		writeProc("/proc/stb/avs/0/colorformat", rgb ? "rgb" : "cvbs");
	}
	writeProc("/proc/stb/avs/0/fb", scart && rgb ? "high" : "low");
	writeProc("/proc/stb/avs/0/sb", scart && aspect == "4:3" ? "12" : "auto");
}
Row action(const std::string &label, const std::string &key)
{
	Row row;
	row.label = label;
	row.key = key;
	return row;
}
Row entry(const std::string &label, const std::string &value, const std::string &key, bool secret = false)
{
	Row row;
	row.kind = Row::Entry;
	row.label = label;
	row.value = value;
	row.key = key;
	row.secret = secret;
	return row;
}
Row choice(const std::string &label, const std::string &value, const std::string &key,
		   std::vector<std::pair<std::string, std::string>> choices)
{
	Row row;
	row.kind = Row::Choice;
	row.label = label;
	row.value = value;
	row.key = key;
	row.choices = std::move(choices);
	return row;
}
class MediaOSD : public eWidget
{
  public:
	std::string title;
	pts_t position = 0, length = 0;
	bool paused = false;
	explicit MediaOSD(eWidget *parent) : eWidget(parent)
	{
		setTransparent(1);
	}

  protected:
	int event(int value, void *data = nullptr, void *data2 = nullptr) override
	{
		if (value != evtPaint)
			return eWidget::event(value, data, data2);
		auto &painter = *static_cast<gPainter *>(data2);
		const int w = size().width();
		const auto box = [&](int x, int y, int width, int height) {
			return eRect(x, y * size().height() / 140, width, height * size().height() / 140);
		};
		const MagicBoxDrawing::Layout layout(eSize(1280, 720));
		painter.setForegroundColor(gRGB(0x20102645));
		painter.fill(box(0, 0, w, 140));
		painter.setForegroundColor(gRGB(0x36dfff));
		painter.fill(box(0, 0, w, 2));
		painter.setFont(layout.font(30));
		painter.setForegroundColor(gRGB(0xedf6ff));
		painter.renderText(box(24, 12, w - 48, 38), title, gPainter::RT_ELLIPSIS | gPainter::RT_BLEND);
		painter.setForegroundColor(gRGB(0x19416b));
		painter.fill(box(24, 62, w - 48, 8));
		if (length > 0)
		{
			painter.setForegroundColor(gRGB(0xffdf54));
			painter.fill(box(
				24, 62, static_cast<int>(std::clamp<pts_t>(position, 0, length) * (w - 48) / length), 8));
		}
		auto clock = [](pts_t value)
		{
			auto seconds = std::max<pts_t>(0, value / 90000);
			std::ostringstream out;
			out << seconds / 3600 << ':' << std::setw(2) << std::setfill('0') << (seconds / 60) % 60 << ':'
				<< std::setw(2) << seconds % 60;
			return out.str();
		};
		painter.setFont(layout.font(24));
		painter.setForegroundColor(gRGB(0xedf6ff));
		painter.renderText(box(24, 80, w - 48, 30),
						   (paused ? "Ⅱ  " : "▶  ") + clock(position) + "  /  " + clock(length),
						   gPainter::RT_BLEND);
		painter.setForegroundColor(gRGB(0xabc9dc));
		painter.setFont(layout.font(20));
		painter.renderText(box(24, 111, w - 48, 27),
						   "1/3  15 sn     4/6  1 dk     7/9  5 dk     AUDIO  Ses     SUBTITLE  Altyazı",
						   gPainter::RT_BLEND);
		return 0;
	}
};
class Volume : public eWidget
{
  public:
	explicit Volume(eWidget *parent) : eWidget(parent)
	{
		setTransparent(1);
	}

  protected:
	int event(int event, void *data = nullptr, void *data2 = nullptr) override
	{
		if (event != evtPaint)
			return eWidget::event(event, data, data2);
		auto &p = *static_cast<gPainter *>(data2);
		auto volume = eDVBVolumecontrol::getInstance();
		p.setFont(new gFont("MagicBox", 25 * size().height() / 65));
		p.setForegroundColor(gRGB(0x63ef71));
		p.renderText(eRect(0, 0, size().width(), 30 * size().height() / 65),
					 volume->isMuted() ? "SESSİZ" : std::to_string(volume->getVolume()),
					 gPainter::RT_HALIGN_CENTER | gPainter::RT_VALIGN_CENTER | gPainter::RT_BLEND);
		for (int i = 0; i < 32; ++i)
		{
			p.setForegroundColor(
				gRGB(i * 100 / 32 < volume->getVolume() && !volume->isMuted() ? 0x36ef54 : 0x173c21));
			p.fill(eRect(i * size().width() / 32, 38 * size().height() / 65,
					7 * size().width() / 320, 22 * size().height() / 65));
		}
		return 0;
	}
};
} // namespace
extern void quitMainloop(int exitCode);
extern bool magicBoxPythonInitialized();
struct eMagicBoxApplication::State
{
	MagicBox::Settings &settings;
	eMagicBoxHome *home = nullptr;
	MagicBox::FrontPanelText frontPanel;
	ePtr<eTimer> frontPanelTimer = eTimer::create(eApp);
	std::string frontPanelFrame;
	eMagicBoxGame *game = nullptr;
	MagicBoxPad::Hub pads;
	eMagicBoxGamepad *gamepadPanel = nullptr;
	ePtr<eTimer> gamepadTimer = eTimer::create(eApp);
	std::array<uint32_t,MagicBoxPad::Players> padPrevious{};
	bool padBlocked = true;
	std::array<MagicBoxPad::Clock::time_point,4> padRepeat{};
	int gameNextTab = 6;
	bool gameStandby = false;
	eMagicBoxPanel *panel = nullptr;
	eVideoWidget *video = nullptr;
	Volume *volume = nullptr;
	MediaOSD *mediaOSD = nullptr;
	ePtr<eTimer> mediaTimer = eTimer::create(eApp);
	bool onDemand = false, requestedOnDemand = false, resumeOffered = false;
	pts_t savedPosition = 0, savedLength = 0, resumeAt = 0;
	std::chrono::steady_clock::time_point mediaInfoUntil{};
	std::vector<eServiceReference> playlist;
	size_t playlistIndex = 0;
	ePtr<eNavigation> navigation;
	ePtr<eConnection> serviceConnection;
	ePtr<eTimer> gamePreviewTimer = eTimer::create(eApp);
	ePtr<eTimer> gamePreviewSwitchTimer = eTimer::create(eApp);
	ePtr<eTimer> gamePreviewMotionTimer = eTimer::create(eApp);
	std::thread gameMotionWorker;
	std::shared_ptr<std::atomic<bool>> gameMotionActive;
	PreviewClock::time_point gameMotionStarted{}, gameNativeReady{}, gameHandoffAt{};
	pts_t gameHandoffPosition = 0;
	std::string gamePreviewTarget;
	unsigned gameMotionFirst = 0;
	std::atomic<unsigned> gameMotionFrames{0};
	ePtr<eTimer> playTimer = eTimer::create(eApp), volumeTimer = eTimer::create(eApp),
				 tkgsTimer = eTimer::create(eApp), avTimer = eTimer::create(eApp);
	std::function<void()> avRevert;
	eMagicBoxTKGS tkgs;
	eMagicBoxImages images;
	MagicBox::Command command;
	MagicBox::Task task;
	MagicBox::ImageDownload download;
	std::vector<MagicBox::Image> catalog;
	std::unique_ptr<MagicBox::Recordings> recorder;
	std::vector<sigc::connection> connections;
	std::vector<void *> libraries;
	std::unique_ptr<MagicBox::Control> control;
	MagicBox::PlaybackApproval approval;
	std::function<void()> pendingAction;
	bool approvalChangesService = true;
	std::string playing, connecting, previewOwned, failedLive, mediaPath, zapPrevious;
	bool radio = false;
	std::string pendingRadioHistory;
	std::string gamePreview;
	std::string panelKind;
	eServiceReference standbyService;
	bool standby = false, standbyMuted = false;
	bool fullscreen = false, ready = false, modal = false, paused = false;
	int pinTries = 0;
	std::chrono::steady_clock::time_point pinBlockedUntil{};
	explicit State(MagicBox::Settings &config) : settings(config) {}
	ePtr<iPlayableService> service() const
	{
		ePtr<iPlayableService> value;
		if (navigation)
			navigation->getCurrentService(value);
		return value;
	}
	bool timeshift() const
	{
		auto current = service();
		ePtr<iTimeshiftService> value;
		return current && !current->timeshift(value) && value && value->isTimeshiftEnabled();
	}
	bool busy() const
	{
		return command.busy() || task.busy() || download.busy() || static_cast<bool>(avRevert);
	}
	bool recordings() const
	{
		std::vector<ePtr<iRecordableService>> rows;
		if (navigation)
			navigation->getRecordings(rows);
		return !rows.empty();
	}
	bool protectedService(const eServiceReference &reference) const
	{
		if (!settings.boolean("config.ParentalControl.configured") ||
			!settings.integer("config.ParentalControl.servicepin.0"))
			return false;
		std::istringstream input(readText("/etc/enigma2/blacklist"));
		std::string line;
		ePtr<iServiceHandler> handler;
		eServiceCenter::getInstance(handler);
		while (std::getline(input, line))
		{
			if (eServiceReference(line).toCompareString() == reference.toCompareString())
				return true;
			if (line.find("FROM BOUQUET") != std::string::npos)
			{
				ePtr<iListableService> list;
				if (!handler->list(eServiceReference(line), list) && list)
				{
					eServiceReference child;
					int count = 0;
					while (!list->getNext(child) && ++count <= 20000)
						if (child.toCompareString() == reference.toCompareString())
							return true;
				}
			}
		}
		if (reference.path.rfind("/", 0) == 0)
			for (const auto &part : std::filesystem::path(reference.path))
				if (part.string().rfind(".", 0) == 0 && part != ".Trash")
					return true;
		const int age = settings.integer("config.ParentalControl.age", 18);
		if (age)
		{
			ePtr<iStaticServiceInformation> info;
			ePtr<eServiceEvent> event;
			ePtr<eParentalData> rating;
			if (!handler->info(reference, info) && info && !info->getEvent(reference, event) && event &&
				!event->getParentalData(rating) && rating && rating->getRating() > 0 &&
				rating->getRating() <= 15 && rating->getRating() + 3 >= age)
				return true;
		}
		return false;
	}
};
eMagicBoxApplication *eMagicBoxApplication::getInstance()
{
	return instance;
}
eMagicBoxApplication::eMagicBoxApplication(eWidgetDesktop *desktop, MagicBox::Settings &settings)
	: eWindow(desktop, 100), m(new State(settings))
{
	instance = this;
	setFlag(wfNoBorder);
	move(ePoint(0, 0));
	resize(desktop->size());
	setBackgroundColor(gRGB(0xff000000));
	auto fonts = fontRenderClass::getInstance();
	fonts->AddFont("/usr/share/enigma2/magicbox/assets/RobotoCondensed.ttf", "MagicBox", 100);
	fonts->AddFont("/usr/share/fonts/DejaVuSans.ttf", "DejaVuSans", 100);
	fonts->AddFont("/usr/share/fonts/DejaVuSans.ttf", "Regular", 100);
	eTextPara::setReplacementFont("Regular");
	eTextPara::setFallbackFont("DejaVuSans");
	for (int face = 0; face < eSubtitleWidget::Subtitle_MAX; ++face)
		eSubtitleWidget::setFontStyle(static_cast<eSubtitleWidget::subfont_t>(face), new gFont("Regular", 36),
									  0, gRGB(0xffffff), gRGB(0U), 2);
	m->video = new eVideoWidget(child());
	// eVideoWidget inherits eLabel's opaque style background. When Home is
	// hidden for a movie, clear a transparent hole for the decoder plane.
	m->video->setBackgroundColor(gRGB(0xff000000));
	m->video->setDecoder(0);
	m->video->setFBSize(size());
	m->video->setZPosition(0);
	m->home = new eMagicBoxHome(child());
	m->home->resize(size());
	m->home->setZPosition(1);
	m->home->show();
	m->panel = new eMagicBoxPanel(child());
	m->panel->resize(size());
	m->panel->setZPosition(2);
	m->panel->hide();
	m->mediaOSD = new MediaOSD(child());
	m->mediaOSD->move(ePoint(38, size().height() - 160));
	m->mediaOSD->resize(eSize(size().width() - 76, 140));
	m->mediaOSD->setZPosition(2);
	m->mediaOSD->hide();
	m->connections.push_back(m->mediaTimer->timeout.connect([this]() { updateMedia(); }));
	m->mediaTimer->start(1000);
	m->volume = new Volume(child());
	m->volume->move(ePoint((size().width() - 320) / 2, size().height() - 120));
	m->volume->resize(eSize(320, 65));
	m->volume->setZPosition(4);
	m->volume->hide();
	m->game = new eMagicBoxGame(child());
	m->gamepadPanel = new eMagicBoxGamepad(child(),m->pads);
	m->gamepadPanel->resize(size());m->gamepadPanel->setZPosition(2);
	m->connections.push_back(m->gamepadTimer->timeout.connect([this](){gamepadTick();}));
	m->gamepadTimer->start(20);
	m->game->resize(size()); m->game->setZPosition(3);
	m->connections.push_back(m->game->closed.connect([this](const std::string &error) {
		m->volume->hide(); m->volume->resize(eSize(320,65));
		m->volume->move(ePoint((size().width()-320)/2,size().height()-120));
		m->home->show(); m->home->setActive(true);
		if(m->home->getTab()!=m->gameNextTab)m->home->setTab(m->gameNextTab);
		m->home->showMessage(error.empty()?"Oyun kapatıldı.":error);
		refreshVideo();
		if(m->gameStandby){m->gameStandby=false;standby(true);}
	}));

	m->connections.push_back(
		m->home->requested.connect(sigc::mem_fun(*this, &eMagicBoxApplication::requested)));
	m->connections.push_back(m->frontPanelTimer->timeout.connect([this]() {
		m->frontPanel.advance();
		writeFrontPanel();
	}));
	m->connections.push_back(m->avTimer->timeout.connect(
		[this]()
		{
			auto revert = std::move(m->avRevert);
			m->avRevert = {};
			if (revert)
				revert();
		}));
	m->connections.push_back(m->playTimer->timeout.connect([this]() { playApproved(); }));
	m->connections.push_back(m->gamePreviewTimer->timeout.connect([this]() { loopGamePreview(); }));
	m->connections.push_back(m->gamePreviewSwitchTimer->timeout.connect([this]() { startGamePreview(); }));
	m->connections.push_back(m->gamePreviewMotionTimer->timeout.connect([this]() { updateGamePreviewMotion(); }));
	m->connections.push_back(m->volumeTimer->timeout.connect(
		[this]()
		{
			m->volume->hide();
			try
			{
				m->settings.update(
					{{"config.audio.volume", std::to_string(eDVBVolumecontrol::getInstance()->getVolume())}});
			}
			catch (const std::exception &)
			{
			}
		}));
	m->connections.push_back(m->tkgs.changed.connect(
		[this](int event)
		{
			if (event == 2)
			{
				eDVBDB::getInstance()->reloadServicelist();
				eDVBDB::getInstance()->reloadBouquets();
				m->home->reloadTV();
			}
			if (m->modal && m->panelKind.rfind("tkgs", 0) == 0)
			{
				if (event == 3)
				{
					std::vector<Row> rows;
					std::istringstream preview(m->tkgs.getPreviewText());
					std::string line;
					while (std::getline(preview, line))
					{
						Row row;
						row.kind = Row::ReadOnly;
						row.label = line;
						rows.push_back(row);
					}
					m->panel->setPage("TKGS  ›  Önizleme", std::move(rows));
					m->panel->selected = {};
					m->panel->accepted = {};
					m->panel->cancelled = [this]() { tkgs(); };
				}
				m->panel->setMessage(m->tkgs.getMessage());
			}
		}));
	m->connections.push_back(m->images.completed.connect(
		[this](int event)
		{
			if (!m->modal || m->panelKind != "images-catalog")
				return;
			if (event)
			{
				m->panel->setMessage(m->images.getError());
				return;
			}
			try
			{
				m->catalog = MagicBox::parseImages(m->images.getData());
				imageCatalog();
			}
			catch (const std::exception &error)
			{
				m->panel->setMessage(error.what());
			}
		}));
	if (auto ci = eDVBCI_UI::getInstance())
		m->connections.push_back(ci->ciStateChanged.connect(
			[this](int slot)
			{
				if (m->modal && m->panelKind == "ci")
					commonInterface(slot);
			}));
	m->connections.push_back(m->tkgsTimer->timeout.connect(
		[this]()
		{
			m->tkgs.checkAutomatic(
				m->standby, m->recordings() || m->busy() || (m->recorder && m->recorder->dueSoon()), 0);
		}));
}
eMagicBoxApplication::~eMagicBoxApplication()
{
	m->home->setActive(false);
	checkpointMedia();
	for (auto &connection : m->connections)
		connection.disconnect();
	if (m->avRevert)
		m->avRevert();
	m->serviceConnection = 0;
	if (m->navigation)
		m->navigation->stopService();
	if (m->recorder)
	{
		m->recorder->changed = {};
		m->recorder.reset();
	}
	if (!m->zapPrevious.empty())
		writeProc("/proc/stb/video/zapmode", m->zapPrevious);
	instance = nullptr;
	delete m;
}
void eMagicBoxApplication::start()
{
	if (readText("/proc/stb/info/vumodel") != "duo" || readText("/proc/stb/info/chipset") != "7335")
		throw std::runtime_error("Magic Box bu sürümde Vu+ Duo / BCM7335 içindir.");
	const auto directory = eEnv::resolve("${libdir}/enigma2/python/Plugins/SystemPlugins/ServiceMP3");
	for (const auto &file : std::filesystem::directory_iterator(directory))
		if (file.path().extension() == ".so" && file.path().filename().string().rfind("servicemp3", 0) == 0)
		{
			void *library = dlopen(file.path().c_str(), RTLD_NOW | RTLD_GLOBAL);
			if (!library)
				throw std::runtime_error("C++ medya servisi yüklenemedi.");
			m->libraries.push_back(library);
		}
	if (m->libraries.empty())
		throw std::runtime_error("C++ medya servisi bulunamadı.");
	if (magicBoxPythonInitialized())
		throw std::runtime_error("Yerel Magic Box yolunda Python yorumlayıcısı başlatılamaz.");
	ePtr<iServiceHandler> handler;
	eServiceCenter::getInstance(handler);
	m->navigation = eNavigation::getInstance();
	if (!m->navigation)
		m->navigation = new eNavigation(handler, 0);
	m->navigation->connectEvent(sigc::mem_fun(*this, &eMagicBoxApplication::serviceEvent),
								m->serviceConnection);
	const auto zone = m->settings.get("config.timezone.area", "Europe") + "/" +
					  m->settings.get("config.timezone.val", "Istanbul");
	if (zone.find("..") == std::string::npos && zone.size() < 128 &&
		std::filesystem::is_regular_file("/usr/share/zoneinfo/" + zone))
	{
		setenv("TZ", zone.c_str(), 1);
		tzset();
	}
	m->recorder = std::make_unique<MagicBox::Recordings>(m->navigation, m->settings);
	m->recorder->changed = [this]()
	{
		if (m->modal && m->panelKind == "recordings")
			recordings();
	};
	if (auto av = eAVSwitch::getInstance())
		av->setInput(0);
	if (auto time = eDVBLocalTimeHandler::getInstance())
		time->setUseDVBTime(m->settings.boolean("config.misc.useTransponderTime", true));
	if (auto epg = eEPGCache::getInstance())
	{
		auto path = m->settings.get("config.misc.epgcache_filename", "/media/hdd/epg.dat");
		if (access(std::filesystem::path(path).parent_path().c_str(), W_OK))
			path = "/tmp/epg.dat";
		epg->setEpgSources(m->settings.integer(
			"config.epg.sources", eEPGCache::NOWNEXT | eEPGCache::SCHEDULE | eEPGCache::SCHEDULE_OTHER));
		epg->setCacheFile(path.c_str());
	}
	if (auto ci = eDVBCIInterfaces::getInstance())
		ci->loadNativeRules();
	configureTuners();
	const auto mode = m->settings.get("config.magicbox.videomode");
	if (!mode.empty() && readText("/proc/stb/video/videomode_choices").find(mode) != std::string::npos)
		writeProc("/proc/stb/video/videomode", mode);
	const auto aspect = m->settings.get("config.av.aspect", "16:9");
	writeProc("/proc/stb/video/aspect", aspect);
	if (MagicBoxDrawing::isScartMode(mode))
		setScartOutput(mode, aspect, m->settings.get("config.av.colorformat", "rgb") == "rgb");
	if (access("/proc/stb/audio/ac3", F_OK) == 0)
		writeProc("/proc/stb/audio/ac3",
				  m->settings.boolean("config.av.downmix_ac3", true) ? "downmix" : "passthrough");
	updateDisplayLayout();
	auto volume = eDVBVolumecontrol::getInstance();
	const int level = m->settings.integer("config.audio.volume", 20);
	volume->setVolume(level, level);
	{
		ePtr<iPlayableService> warm;
		handler->play(eServiceReference(eServiceReference::idServiceMP3, 0, "/dev/null"), warm);
	}
	rootSettings();
	fullscreen(false);
	show();
	m->home->setActive(true);
	refreshVideo();
	m->tkgsTimer->start(60000);
	m->control = std::make_unique<MagicBox::Control>(
		[this](const std::string &data)
		{
			std::unique_ptr<json_object, decltype(&json_object_put)> request(json_tokener_parse(data.c_str()),
																			 json_object_put);
			json_object *value = nullptr;
			if (!request || !json_object_object_get_ex(request.get(), "action", &value) ||
				!json_object_is_type(value, json_type_string))
				throw std::runtime_error("Geçersiz yerel istek.");
			const std::string action = json_object_get_string(value);
			if (action == "key")
			{
				if (!json_object_object_get_ex(request.get(), "code", &value) ||
					!json_object_is_type(value, json_type_int))
					throw std::runtime_error("Geçersiz tuş.");
				const int code = json_object_get_int(value);
				if (code < 0 || code > KEY_MAX)
					throw std::runtime_error("Geçersiz tuş.");
				key(code, 0);
			}

			else if (action == "game_input") {
				if(!json_object_object_get_ex(request.get(),"buttons",&value)||!json_object_is_type(value,json_type_int))throw std::runtime_error("Oyun girişi geçersiz.");
				int buttons=json_object_get_int(value),duration=120;
				if(json_object_object_get_ex(request.get(),"duration_ms",&value))duration=json_object_get_int(value);
				if(buttons<0||buttons>65535||duration<1||duration>2000)throw std::runtime_error("Oyun girişi geçersiz.");
				m->game->input(buttons,duration);
			}
            else if (action == "game_benchmark") {
                if(!json_object_object_get_ex(request.get(),"enabled",&value)||!json_object_is_type(value,json_type_boolean))
                    throw std::runtime_error("Oyun ölçümü geçersiz.");
                m->game->benchmark(json_object_get_boolean(value));
            }
            else if(action=="game_renderer"){
                if(!json_object_object_get_ex(request.get(),"mode",&value)||!json_object_is_type(value,json_type_string))throw std::runtime_error("Oyun çizim yolu geçersiz.");
                const std::string mode=json_object_get_string(value);
                if(mode!="hardware"&&mode!="software"&&mode!="palette32")throw std::runtime_error("Oyun çizim yolu geçersiz.");
                m->game->renderer(mode=="software"?1:mode=="palette32"?2:0);
            }
			else if (action == "volume")
			{
				if (!json_object_object_get_ex(request.get(), "level", &value) ||
					!json_object_is_type(value, json_type_int))
					throw std::runtime_error("Geçersiz ses değeri.");
				const int level = json_object_get_int(value);
				if (level < 0 || level > 100)
					throw std::runtime_error("Geçersiz ses değeri.");
				auto volume = eDVBVolumecontrol::getInstance();
				volume->setVolume(level, level);
				if (json_object_object_get_ex(request.get(), "muted", &value) &&
					json_object_is_type(value, json_type_boolean))
				{
					if (json_object_get_boolean(value))
						volume->volumeMute();
					else
						volume->volumeUnMute();
				}
			}
			else if (action != "snapshot")
				throw std::runtime_error("Bilinmeyen yerel istek.");
			std::unique_ptr<json_object, decltype(&json_object_put)> result(
				json_tokener_parse(m->home->getMetrics().c_str()), json_object_put);
			json_object_object_add(result.get(), "runtime", json_object_new_string("cpp"));
			std::unique_ptr<json_object,decltype(&json_object_put)> gameState(json_tokener_parse(m->game->metrics().c_str()),json_object_put);
			json_object_object_foreach(gameState.get(),gameKey,gameValue) {json_object_object_add(result.get(),gameKey,json_object_get(gameValue));}
			std::unique_ptr<json_object,decltype(&json_object_put)> padsState(json_tokener_parse(m->gamepadPanel->metrics().c_str()),json_object_put);
			json_object_object_foreach(padsState.get(),padKey,padValue) {json_object_object_add(result.get(),padKey,json_object_get(padValue));}

			json_object_object_add(result.get(), "timeshift_enabled",
								   json_object_new_boolean(m->timeshift()));
			json_object_object_add(result.get(), "media_osd_visible",
								   json_object_new_boolean(m->mediaOSD->isVisible()));
			json_object_object_add(result.get(), "paused", json_object_new_boolean(m->paused));
			json_object_object_add(result.get(), "play_position_pts",
								   json_object_new_int64(m->savedPosition));
			json_object_object_add(result.get(), "play_length_pts", json_object_new_int64(m->savedLength));
			json_object_object_add(result.get(), "python_bridge", json_object_new_boolean(false));
			json_object_object_add(result.get(), "python_initialized",
								   json_object_new_boolean(magicBoxPythonInitialized()));
			json_object_object_add(result.get(), "volume",
								   json_object_new_int(eDVBVolumecontrol::getInstance()->getVolume()));
			json_object_object_add(result.get(), "muted",
								   json_object_new_boolean(eDVBVolumecontrol::getInstance()->isMuted()));
			json_object_object_add(result.get(), "panel_open", json_object_new_boolean(m->modal));
			json_object_object_add(result.get(), "panel_kind", json_object_new_string(m->panelKind.c_str()));
			json_object_object_add(result.get(), "connecting", json_object_new_boolean(!m->connecting.empty()));
			json_object_object_add(result.get(), "preview_owned", json_object_new_boolean(!m->previewOwned.empty()));
			json_object_object_add(result.get(), "game_preview_ready",
				json_object_new_boolean(!m->gamePreview.empty() && m->ready && !m->home->gamePreviewHeld()));
			json_object_object_add(result.get(), "game_preview_motion_frames", json_object_new_int64(m->gameMotionFrames.load()));
			json_object_object_add(result.get(), "media_active", json_object_new_boolean(m->onDemand));
			json_object_object_add(result.get(), "standby", json_object_new_boolean(m->standby));
			json_object_object_add(result.get(), "critical_operation", json_object_new_boolean(m->busy()));
			auto service = m->service();
			ePtr<iServiceInformation> info;
			ePtr<iAudioTrackSelection> audio;
			std::string name;
			if (service)
			{
				service->info(info);
				service->audioTracks(audio);
				if (info)
					info->getName(name);
			}
			json_object_object_add(result.get(), "playing_name", json_object_new_string(name.c_str()));
			json_object_object_add(result.get(), "front_panel_text", json_object_new_string(m->frontPanelFrame.c_str()));
			json_object_object_add(
				result.get(), "video_width",
				json_object_new_int(info ? info->getInfo(iServiceInformation::sVideoWidth) : 0));
			json_object_object_add(
				result.get(), "video_height",
				json_object_new_int(info ? info->getInfo(iServiceInformation::sVideoHeight) : 0));
			json_object_object_add(result.get(), "audio_tracks",
								   json_object_new_int(audio ? audio->getNumberOfTracks() : 0));
			json_object_object_add(result.get(), "audio_current_track",
				json_object_new_int(audio && m->modal && m->panelKind == "audio-tracks"
					? audio->getCurrentTrack() : -1));
			json_object_object_add(result.get(), "recordings", json_object_new_boolean(m->recordings()));
			json_object_object_add(result.get(), "recording_due_soon",
								   json_object_new_boolean(m->recorder && m->recorder->dueSoon()));
			return std::string(json_object_to_json_string_ext(result.get(), JSON_C_TO_STRING_PLAIN));
		});
}
void eMagicBoxApplication::fullscreen(bool enabled)
{
	m->fullscreen = enabled;
	if (!enabled)
		m->mediaOSD->hide();
	m->home->setFullscreen(enabled);
	const eServiceReference reference(m->home->getService());
	const bool hold = enabled && reference.type == eServiceReference::idServiceMP3 &&
					  (reference.path.rfind("http://", 0) == 0 || reference.path.rfind("https://", 0) == 0);
	if (hold && m->zapPrevious.empty() &&
		readText("/proc/stb/video/zapmode_choices").find("hold") != std::string::npos)
	{
		m->zapPrevious = readText("/proc/stb/video/zapmode");
		writeProc("/proc/stb/video/zapmode", "hold");
	}
	else if (!hold && !m->zapPrevious.empty())
	{
		writeProc("/proc/stb/video/zapmode", m->zapPrevious);
		m->zapPrevious.clear();
	}
	positionVideo();
	refreshVideo();
}
eRect eMagicBoxApplication::videoRect(const eSize &picture) const
{
	if (m->fullscreen)
		return eRect(ePoint(0, 0), size());

	const MagicBoxDrawing::Layout layout(size());
	const auto panel = layout.preview();
	if (picture.isEmpty())
		return panel;
	const double pixelAspect = layout.scart ? (4.0 * size().height()) / (3.0 * size().width()) : 1.0;
	const double pictureWidth = picture.width() / pixelAspect;
	const double scale = std::min(panel.width() / pictureWidth, double(panel.height()) / picture.height());
	const eSize fitted(int(pictureWidth * scale), int(picture.height() * scale));
	return eRect(panel.topLeft() + ePoint((panel.width() - fitted.width()) / 2,
											 (panel.height() - fitted.height()) / 2), fitted);
}
void eMagicBoxApplication::updateDisplayLayout()
{
	MagicBoxDrawing::setScartLayout(
		MagicBoxDrawing::isScartMode(readText("/proc/stb/video/videomode")));
	const MagicBoxDrawing::Layout layout(size());
	const auto media = layout.box(38, 560, 1204, 140);
	m->mediaOSD->move(media.topLeft());
	m->mediaOSD->resize(media.size());
	m->home->layoutChanged();
	m->panel->invalidate();
	m->gamepadPanel->invalidate();
	positionVideo();
}
void eMagicBoxApplication::positionVideo(const eSize &picture)
{
	const auto rect = videoRect(picture);
	m->video->move(rect.topLeft());
	m->video->resize(rect.size());
}
void eMagicBoxApplication::refreshVideo()
{
	refreshFrontPanel();
	if(m->game && m->game->active()) {m->home->hide();m->video->hide();m->mediaOSD->hide();return;}

	if (m->onDemand && m->fullscreen && !m->modal)
		m->home->hide();
	else
		m->home->show();
	if (!m->onDemand || !m->fullscreen || m->modal)
		m->mediaOSD->hide();
	const auto selected = eServiceReference(m->home->getService()).toCompareString();
	const int tab = m->home->getTab();
	const bool gamePreview = tab == 6 && m->home->gamePreviewVisible();
	if (!m->modal && !m->radio &&
		(m->fullscreen || gamePreview ||
			(m->ready && tab != 2 && tab != 4 && tab != 6 && !selected.empty() && selected == m->playing)))
		m->video->show();
	else
		m->video->hide();
}
void eMagicBoxApplication::refreshFrontPanel()
{
	static constexpr std::array<const char *, MagicBoxDrawing::tabs.size()> sections = {
		"TV", "IPTV", "MEDYA", "FAVORI", "AYAR", "NOST", "GAMES", "RADYO"
	};
	std::string title;
	if (m->standby)
		title = "Bekleme";
	else if (m->modal && m->panel->isVisible())
		title = m->panel->selectedLabel();
	else if (m->fullscreen)
		title = m->mediaOSD->title;
	if (title.empty())
		title = m->home->getFrontPanelName();
	if (m->frontPanel.setTitle(m->standby ? "" : sections[m->home->getTab()], title))
		writeFrontPanel();
}
void eMagicBoxApplication::writeFrontPanel()
{
	m->frontPanelTimer->stop();
#ifdef HAVE_TEXTLCD
	auto lcd = eLCD::getInstance();
	const auto frame = m->frontPanel.frame();
	if (!lcd || !lcd->writeText(frame))
		return;
	m->frontPanelFrame = frame;
	if (m->frontPanel.scrolls())
		m->frontPanelTimer->start(m->frontPanel.atEdge() ? FrontPanelHoldMs : FrontPanelScrollMs, true);
#endif
}
void eMagicBoxApplication::cancelPreview()
{
	m->gamePreviewTimer->stop();
	m->gamePreviewSwitchTimer->stop();
	stopGamePreviewMotion();
	if (!m->gamePreview.empty())
	{
		m->gamePreview.clear();
		m->ready = false;
		m->video->hide();
		m->navigation->stopService();
		positionVideo();
		m->home->setGamePreviewVisible(false);
	}
	// A modal media dialog deactivates Home and cancels its preview timer.
	// The foreground movie may still be prerolling when the resume prompt
	// opens; cancelling a preview must not stop that movie's connection.
	if (m->onDemand && m->fullscreen)
		return;
	m->playTimer->stop();
	// Radio keeps playing while the listener browses the station list.
	if (m->radio)
		return;
	if (!m->connecting.empty() || !m->previewOwned.empty())
		if (!m->timeshift())
		{
			m->navigation->stopService();
			m->playing.clear();
			m->ready = false;
		}
	m->connecting.clear();
	m->previewOwned.clear();
	refreshVideo();
}
void eMagicBoxApplication::requestGamePreview()
{
	const auto path = m->home->getGameVideo();
	if (m->modal || m->standby || m->fullscreen || m->game->active() || m->busy() || m->timeshift())
		return;
	if (path.empty())
	{
		cancelPreview();
		const auto snap = m->home->getGameSnap();
		if (!snap.empty())
		{
			ePtr<gPixmap> frame;
			loadPNG(frame, snap.c_str(), 0, 0);
			if (frame)
				m->home->setGamePreviewFrame(frame, videoRect(frame->size()));
		}
		return;
	}
	if (path == m->gamePreviewTarget || (m->gamePreviewTarget.empty() && path == m->gamePreview))
		return;

	m->gamePreviewSwitchTimer->stop();
	stopGamePreviewMotion();
	if (path == m->gamePreview && m->ready)
		return;

	m->gamePreviewTarget = path;
	m->gameMotionStarted = PreviewClock::now();
	m->gameNativeReady = {};
	m->gameHandoffAt = {};
	m->gameHandoffPosition = 0;

	GamePreviewMotion motion;
	ePtr<gMainDC> display;
	ePtr<gPixmap> firstFrame;
	if (!gMainDC::getInstance(display) && motion.open(path))
		firstFrame = motion.decode();
	if (!firstFrame)
	{
		startGamePreview();
		return;
	}

	const auto rect = videoRect(firstFrame->size());
	const auto started = m->gameMotionStarted;
	const auto active = std::make_shared<std::atomic<bool>>(true);
	m->gameMotionActive = active;
	m->gameMotionFirst = motion.first;
	m->home->setGamePreviewFrame(firstFrame, rect);
	++m->gameMotionFrames;
	try
	{
		m->gameMotionWorker = std::thread([this, motion = std::move(motion), display, rect, active, started]() mutable {
			for (unsigned index = 1; index < motion.count && active->load(); ++index)
			{
				auto frame = motion.decode();
				if (!frame)
					break;
				std::this_thread::sleep_until(started + std::chrono::milliseconds(index * PreviewFrameMs));
				if (!active->load())
					break;
				display->presentPreviewFrame(frame, rect, active);
				++m->gameMotionFrames;
			}
		});
	}
	catch (const std::system_error &)
	{
		stopGamePreviewMotion();
		m->gamePreviewTarget = path;
		startGamePreview();
		return;
	}
	m->gamePreviewMotionTimer->start(40, true);
	// Publish the first moving preview frame before reopening the decoder.
	m->gamePreviewSwitchTimer->start(40, true);
}
void eMagicBoxApplication::stopGamePreviewMotion()
{
	m->gamePreviewMotionTimer->stop();
	m->gamePreviewTarget.clear();
	if (m->gameMotionActive)
		m->gameMotionActive->store(false);
	if (m->gameMotionWorker.joinable())
		m->gameMotionWorker.join();
	m->gameMotionActive.reset();
	m->home->setGamePreviewFrame(nullptr);
}
void eMagicBoxApplication::startGamePreview()
{
	const auto path = m->gamePreviewTarget;
	if (path.empty() || path != m->home->getGameVideo())
		return;
	if (m->modal || m->standby || m->fullscreen || m->game->active() || m->busy() || m->timeshift())
	{
		stopGamePreviewMotion();
		return;
	}
	m->gamePreviewTimer->stop();
	m->gamePreview.clear();
	m->navigation->stopService();
	m->playing.clear();
	m->connecting.clear();
	m->previewOwned.clear();
	m->ready = false;
	m->home->setPlaybackState(false, "");
	m->gamePreview = path;
	m->gamePreviewTimer->start(3500, true);
	if (m->navigation->playService(eServiceReference(eServiceReference::idServiceMP3, 0, path)))
		cancelPreview();
}
void eMagicBoxApplication::updateGamePreviewMotion()
{
	const auto now = PreviewClock::now();
	const int elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - m->gameMotionStarted).count();
	const unsigned index = elapsed / PreviewFrameMs;

	if (m->ready && m->gamePreview == m->gamePreviewTarget && m->gameNativeReady != PreviewClock::time_point{})
	{
		const auto nativeAge = std::chrono::duration_cast<std::chrono::milliseconds>(now - m->gameNativeReady).count();
		if (nativeAge >= 120)
		{
			const auto current = m->service();
			ePtr<iSeekableService> seek;
			pts_t position = 0;
			const bool positioned = current && !current->seek(seek) && seek && !seek->getPlayPosition(position);
			const pts_t expected = (m->gameMotionFirst + index) * PreviewFramePts;
			if (m->gameHandoffAt == PreviewClock::time_point{})
			{
				if (positioned && position >= expected - 7200)
				{
					stopGamePreviewMotion();
					return;
				}
				m->gameHandoffPosition = expected + 18000;
				if (seek && !seek->seekTo(m->gameHandoffPosition))
					m->gameHandoffAt = now + std::chrono::milliseconds(200);
				else
					m->gameHandoffAt = now + std::chrono::milliseconds(360);
			}
			else if ((now >= m->gameHandoffAt && positioned && position >= m->gameHandoffPosition - 7200) ||
					 nativeAge >= 1450)
			{
				stopGamePreviewMotion();
				return;
			}
		}
	}

	m->gamePreviewMotionTimer->start(40, true);
}
void eMagicBoxApplication::loopGamePreview()
{
	if (m->gamePreview.empty())
		return;
	auto current = m->service();
	ePtr<iSeekableService> seek;
	if (!m->ready || !current || current->seek(seek) || !seek || seek->seekTo(0))
		cancelPreview();
}
void eMagicBoxApplication::requestPlayback(bool full, bool preview)
{
	const auto source = m->home->getService();
	if (source.empty())
		return;
	const eServiceReference reference(source);
	const bool same = reference.toCompareString() == m->playing;
	m->requestedOnDemand = m->home->getGroup() == "vod" || m->home->getGroup() == "episode";
	if (!preview)
		m->playlist.clear();
	m->pendingAction = {};
	m->approvalChangesService = true;
	m->approval.request(source, full && m->home->getGroup() != "radio", preview,
		m->protectedService(reference), !same && m->timeshift(), m->home->getRadioStationId());
	approval();
}
void eMagicBoxApplication::approval()
{
	const auto token = m->approval.token();
	if (m->approval.step() == Step::BlockedPreview)
	{
		m->home->setPlaybackState(false, "Kanalı açmak için OK tuşuna basın.");
		return;
	}
	if (m->approval.step() == Step::Play)
	{
		m->playTimer->start(0, true);
		return;
	}
	if (m->approval.step() != Step::Pin && m->approval.step() != Step::Timeshift)
		return;
	m->modal = true;
	m->home->setActive(false);
	m->panel->selected = {};
	if (m->approval.step() == Step::Pin)
	{
		m->panel->setPage("PIN kontrolü", {entry("PIN", "", "pin", true)}, "Onayla");
		m->panel->accepted = [this, token]()
		{
			if (std::chrono::steady_clock::now() < m->pinBlockedUntil)
			{
				m->panel->setMessage("Çok fazla deneme yapıldı. Lütfen bekleyin.");
				return;
			}
			const auto value = m->panel->rows()[0].value;
			auto expected = m->settings.get("config.ParentalControl.servicepin.0");
			std::string normalized = value;
			while (normalized.size() > 1 && normalized[0] == '0')
				normalized.erase(normalized.begin());
			while (expected.size() > 1 && expected[0] == '0')
				expected.erase(expected.begin());
			if (normalized != expected)
			{
				if (++m->pinTries >=
					m->settings.integer("config.ParentalControl.retries.servicepin.tries", 3))
				{
					m->pinBlockedUntil = std::chrono::steady_clock::now() +
										 std::chrono::minutes(m->settings.integer(
											 "config.ParentalControl.retries.servicepin.time", 3));
					m->pinTries = 0;
				}
				m->panel->setMessage("PIN yanlış.");
				return;
			}
			m->pinTries = 0;
			m->approval.answer(token, true, m->approvalChangesService && m->timeshift());
			closePanel();
			approval();
		};
	}
	else
	{
		m->panel->setPage("Zaman kaydırma",
						  {action("Kaydet ve devam et", "save"), action("Kaydetmeden devam et", "discard")});
		m->panel->accepted = {};
		m->panel->selected = [this, token](int index)
		{
			auto current = m->service();
			ePtr<iTimeshiftService> timeshift;
			if (current && !current->timeshift(timeshift) && timeshift && timeshift->isTimeshiftEnabled())
			{
				const auto saved = timeshift->getTimeshiftFilename();
				if (index == 0 && timeshift->saveTimeshiftFile())
				{
					m->panel->setMessage("Zaman kaydırma kaydedilemedi; mevcut yayın korundu.");
					return;
				}
				if (timeshift->stopTimeshift())
				{
					m->panel->setMessage("Zaman kaydırma durdurulamadı; mevcut yayın korundu.");
					return;
				}
				if (index == 0 && !saved.empty())
				{
					const auto source = std::filesystem::path(saved);
					const auto target =
						source.parent_path() / ("Timeshift-" + std::to_string(time(nullptr)) + ".ts");
					std::error_code error;
					if (std::filesystem::exists(target))
						error = std::make_error_code(std::errc::file_exists);
					else
						std::filesystem::rename(source, target, error);
					if (error)
					{
						m->panel->setMessage("Zaman kaydırma " + saved + " dosyasında korundu.");
						return;
					}
					for (const auto &suffix : {".sc", ".cuts"})
					{
						const auto file = saved + suffix;
						if (std::filesystem::exists(file))
							std::filesystem::rename(file, target.string() + suffix, error);
					}
				}
			}
			m->approval.answer(token, true, false);
			closePanel();
			approval();
		};
	}
	m->panel->cancelled = [this, token]()
	{
		m->approval.answer(token, false, m->timeshift());
		if (m->fullscreen && m->approvalChangesService)
			m->home->restoreServiceSelection(m->playing);
		m->pendingAction = {};
		closePanel();
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::playApproved()
{
	auto request = m->approval.ready(m->approval.token());
	if (!request)
		return;
	m->approval.cancel();
	if (m->pendingAction)
	{
		auto action = std::move(m->pendingAction);
		m->pendingAction = {};
		action();
		return;
	}
	eServiceReference reference(request->reference);
	if (reference.getName().empty())
		reference.setName(m->home->getName());
	checkpointMedia();
	m->radio = reference.type == eServiceReference::idServiceMP3 && reference.getData(0) == 2;
	m->home->setRadioStation(m->radio ? reference.getName() : "");
	m->onDemand = m->requestedOnDemand;
	m->paused = false;
	m->resumeOffered = false;
	m->savedPosition = 0;
	m->savedLength = 0;
	m->mediaPath = reference.path.rfind("/", 0) == 0 ? reference.path : "";
	m->resumeAt = MagicBox::resumePosition(m->mediaPath);
	m->mediaOSD->title = reference.getName();
	m->mediaInfoUntil = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	if (request->fullscreen)
		fullscreen(true);
	const auto target = reference.toCompareString();
	const bool retryLive = !request->preview && target == m->failedLive;
	m->pendingRadioHistory = m->radio ? request->radioStationId : "";
	if (target != m->playing || retryLive)
	{
		m->failedLive.clear();
		m->connecting = target;
		m->previewOwned = request->preview ? m->connecting : "";
		m->ready = false;
		m->home->setPlaybackState(false, "Yayına bağlanılıyor…");
		if (m->navigation->playService(reference))
		{
			m->playing.clear();
			m->previewOwned.clear();
			m->home->setPlaybackState(false, "Yayın açılamadı. Yeniden denemek için OK’ye basın.");
			m->connecting.clear();
			m->pendingRadioHistory.clear();
		}
		else
			m->playing = target;
	}
	else if (m->ready && !m->pendingRadioHistory.empty())
	{
		m->home->recordRadioPlay(m->pendingRadioHistory);
		m->pendingRadioHistory.clear();
	}
	refreshVideo();
}
void eMagicBoxApplication::serviceEvent(int event)
{
	if (!m->gamePreview.empty() &&
		(event == iPlayableService::evEOF || event == iPlayableService::evTuneFailed || event == iPlayableService::evEnd))
	{
		if (event != iPlayableService::evEOF)
			m->ready = false;
		m->gamePreviewTimer->start(0, true);
		return;
	}
	if (event == iPlayableService::evEOF && m->onDemand)
	{
		m->savedPosition = m->savedLength;
		checkpointMedia();
		if (m->playlistIndex + 1 < m->playlist.size())
		{
			playPlaylist(m->playlistIndex + 1);
			return;
		}
		stopMedia();
		return;
	}
	if (event == iPlayableService::evTuneFailed || event == iPlayableService::evEOF)
	{
		eServiceReference reference;
		m->navigation->getCurrentServiceReference(reference);
		if (!m->onDemand && reference.type == eServiceReference::idServiceMP3 &&
			(reference.path.rfind("http://", 0) == 0 || reference.path.rfind("https://", 0) == 0))
			m->failedLive = reference.toCompareString();
		m->ready = false;
		m->connecting.clear();
		m->pendingRadioHistory.clear();
		m->home->setPlaybackState(false, m->failedLive.empty() ? "Yayın açılamadı veya sona erdi." :
			"Yayın kesildi. Yeniden bağlanmak için OK’ye basın.");
		refreshVideo();
		return;
	}
	if (event == iPlayableService::evUpdatedInfo || event == iPlayableService::evGstreamerPlayStarted ||
		event == iPlayableService::evVideoSizeChanged)
	{
		if (!m->failedLive.empty() && m->failedLive == m->playing)
			return;
		auto current = m->service();
		ePtr<iServiceInformation> info;
		if (current)
			current->info(info);
		const bool wasReady = m->ready;
		if (m->radio)
		{
			m->ready = m->ready || event == iPlayableService::evGstreamerPlayStarted;
			if (current && event == iPlayableService::evGstreamerPlayStarted && !m->pendingRadioHistory.empty())
			{
				m->home->recordRadioPlay(m->pendingRadioHistory);
				m->pendingRadioHistory.clear();
			}
		}
		else
			m->ready = (info && info->getInfo(iServiceInformation::sVideoWidth) > 0) ||
					   (m->onDemand && event == iPlayableService::evGstreamerPlayStarted);
		if (m->ready)
		{
			if (!m->gamePreview.empty() && !wasReady)
				m->gamePreviewTimer->stop();
			m->connecting.clear();
			m->previewOwned.clear();
		}
		if (m->gamePreview.empty())
			m->home->setPlaybackState(m->ready, m->ready ? "" : "Yayın bekleniyor.");
		else if (m->ready && info)
		{
			positionVideo(eSize(info->getInfo(iServiceInformation::sVideoWidth),
								info->getInfo(iServiceInformation::sVideoHeight)));
			m->home->setGamePreviewVisible(true);
			if (!wasReady && m->gamePreview == m->gamePreviewTarget)
			{
				if (m->gameMotionActive)
					m->gameNativeReady = PreviewClock::now();
				else
					m->gamePreviewTarget.clear();
			}
		}
		refreshVideo();
	}
}
void eMagicBoxApplication::closePanel()
{
	m->gamepadPanel->dismiss();
	m->panel->hide();
	m->modal = false;
	m->panelKind.clear();
	m->home->setActive(true);
	refreshVideo();
}
void eMagicBoxApplication::account(bool nostalji)
{
	m->modal = true;
	m->home->setActive(false);
	m->panel->setPage(nostalji ? "Settings  ›  Nostalji TV hesabı" : "Settings  ›  IPTV hesabı",
					  {entry("Sunucu URL", "", "url"), entry("Kullanıcı adı", "", "username"),
					   entry("Parola", "", "password", true)},
					  "Bağlan");
	m->panel->selected = {};
	m->panel->accepted = [this, nostalji]()
	{
		const auto fields = m->panel->rows();
		m->panel->setMessage("Hesap kontrol ediliyor…");
		if (nostalji)
			m->home->saveNostaljiAccount(fields[0].value, fields[1].value, fields[2].value);
		else
			m->home->saveAccount(fields[0].value, fields[1].value, fields[2].value);
	};
	m->panel->cancelled = [this]()
	{
		m->home->cancelAccount();
		closePanel();
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::rootSettings()
{
	auto array = json_object_new_array();
	for (const auto &label : {"Türksat TKGS", "IPTV hesabı", "Nostalji TV hesabı", "Ses ve görüntü",
							  "Cihaz bilgileri", "Ebeveyn kontrolü", "Ağ", "Kayıtlar", "Yazılım güncelleme",
							  "İmajlar ve yedekleme", "Bekleme / yeniden başlat", "Ortak arayüz (CI)", "Gamepad Settings", "Games"})
		json_object_array_add(array, json_object_new_string(label));
	m->home->setSettings(json_object_to_json_string_ext(array, JSON_C_TO_STRING_PLAIN));
	json_object_put(array);
}
void eMagicBoxApplication::openSettings(int index)
{
	const bool protectedScreen =
		m->settings.integer("config.ParentalControl.servicepin.0") &&
		((index == 5 && (m->settings.boolean("config.ParentalControl.configured") ||
						 m->settings.boolean("config.ParentalControl.setuppinactive"))) ||
		 (m->settings.boolean("config.ParentalControl.setuppinactive") &&
		  (m->settings.boolean("config.ParentalControl.config_sections.main_menu") ||
		   m->settings.boolean("config.ParentalControl.config_sections.configuration"))));
	if (protectedScreen)
	{
		m->pendingAction = [this, index]() { settingsPage(index); };
		m->approvalChangesService = false;
		m->approval.request("native-settings", false, false, true, false);
		approval();
	}
	else
		settingsPage(index);
}
void eMagicBoxApplication::settingsPage(int index)
{
	switch (index)
	{
	case 0:
		tkgs();
		break;
	case 1:
		account(false);
		break;
	case 2:
		account(true);
		break;
	case 3:
		audioVideo();
		break;
	case 4:
		showInformation();
		break;
	case 5:
		parental();
		break;
	case 6:
		network();
		break;
	case 7:
		recordings();
		break;
	case 8:
		updates();
		break;
	case 9:
		imageTools();
		break;
	case 10:
		power();
		break;
	case 11:
		commonInterface();
		break;
	case 12:
		gamepadSettings();
		break;
	case 13:
		gamesSettings();
		break;
	default:
		break;
	}
}
void eMagicBoxApplication::requested(int action)
{
	switch (action)
	{
	case 0:
		requestPlayback(false, true);
		break;
	case 1:
		requestPlayback(true, false);
		break;
	case 2:
		rootSettings();
		break;
	case 3:
		openSettings(1);
		break;
	case 4:
		openSettings(m->home->getSelection());
		break;
	case 5:
		fullscreen(false);
		break;
	case 6:
	case 12:
		closePanel();
		m->home->reloadAccount();
		break;
	case 7:
	case 13:
		if (m->modal)
			m->panel->setMessage(m->home->getMessage());
		break;
	case 8:
		refreshVideo();
		break;
	case 9:
		media(m->home->getService());
		break;
	case 10:
		cancelPreview();
		break;
	case 11:
		openSettings(2);
		break;
	case 15:
		game(m->home->getGroup(),m->home->getService());
		break;
	case 16:
		openSettings(13);
		break;
	case 17:
		requestGamePreview();
		break;
	case 14:
		m->approval.tabChanged(m->home->getTab());
		m->pendingAction = {};
		if (m->radio)
		{
			m->navigation->stopService();
			m->radio = false;
			m->pendingRadioHistory.clear();
			m->ready = false;
			m->playing.clear();
			m->connecting.clear();
			m->failedLive.clear();
			m->home->setRadioStation("");
			m->home->setPlaybackState(false, "");
		}
		break;
	default:
		break;
	}
}
void eMagicBoxApplication::gamesSettings()
{
	cancelPreview();
	m->modal = true;
	m->panelKind = "games-settings";
	m->home->setActive(false);
	auto scanlines = action("Scanlines", GameScanlinesSetting);
	scanlines.value = m->settings.boolean(GameScanlinesSetting) ? "Açık" : "Kapalı";
	auto fps = action("FPS göstergesi", GameFpsSetting);
	fps.value = m->settings.boolean(GameFpsSetting, true) ? "Açık" : "Kapalı";
	auto lag = action("Giriş gecikmesi göstergesi", GameLagSetting);
	lag.value = m->settings.boolean(GameLagSetting, true) ? "Açık" : "Kapalı";
	std::vector<Row> rows{std::move(scanlines), action("Gamepad Options", "gamepad"),
		std::move(fps), std::move(lag)};
	if (MagicBoxDrawing::isScartMode(readText("/proc/stb/video/videomode")))
	{
		auto scart60 = action("SCART otomatik 50/60 Hz", GameScart60Setting);
		scart60.value = m->settings.boolean(GameScart60Setting, true) ? "Açık" : "Kapalı";
		rows.push_back(std::move(scart60));
	}
	auto scart240p = action("Oyunlarda 240p (SCART)", GameScart240pSetting);
	scart240p.value = m->settings.boolean(GameScart240pSetting) ? "Açık" : "Kapalı";
	rows.push_back(std::move(scart240p));
	m->panel->setPage("Games  ›  Settings", std::move(rows), "240p, SCART’ta oyunun temposuna göre 50 veya 60 Hz seçer.");
	m->panel->accepted = {};
	m->panel->cancelled = [this]() { closePanel(); };
	m->panel->selected = [this](int index)
	{
		const auto setting = m->panel->rows().at(index).key;
		if (setting == "gamepad")
		{
			gamepadSettings(true);
			return;
		}
		const bool enabled = m->settings.boolean(setting, setting == GameScart60Setting ||
			setting == GameFpsSetting || setting == GameLagSetting);
		m->settings.update({{setting, enabled ? "False" : "True"}});
		gamesSettings();
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::gamepadSettings(bool fromGames) {
	cancelPreview();m->modal=true;m->panelKind="gamepad-settings";
	m->gamepadPanel->closed = [this, fromGames]() { if (fromGames) gamesSettings(); else closePanel(); };
	m->home->setActive(false);m->panel->hide();m->gamepadPanel->open(fromGames);refreshVideo();
}
void eMagicBoxApplication::gamepadTick() {
	if(m->game->active()||m->standby){m->pads.close();m->padPrevious={};m->padRepeat={};m->padBlocked=true;return;}
	m->pads.poll();
	if(m->gamepadPanel->isVisible()){m->gamepadPanel->tick();m->padPrevious={};m->padRepeat={};m->padBlocked=true;return;}
	if(m->home->getTab()!=6 && m->home->getTab()!=4)return;
	const auto mask=m->pads.mask(0),pressed=mask&~m->padPrevious[0];
	if(m->padBlocked){m->padPrevious[0]=mask;if(!mask)m->padBlocked=false;return;}
	m->padPrevious[0]=mask;
	const auto now=MagicBoxPad::Clock::now();
	for(unsigned n=0;n<4;++n) {
		const unsigned bit=MagicBoxPad::Up+n;
		if(!(mask&(1U<<bit))){m->padRepeat[n]={};continue;}
		if((pressed&(1U<<bit))||now>=m->padRepeat[n]) {
			m->padRepeat[n]=now+std::chrono::milliseconds((pressed&(1U<<bit))?400:120);
			key(n==0?KEY_UP:n==1?KEY_DOWN:n==2?KEY_LEFT:KEY_RIGHT,0);
		}
	}
	if(pressed&((1U<<MagicBoxPad::A)|(1U<<MagicBoxPad::Start)))key(KEY_OK,0);
	else if(pressed&((1U<<MagicBoxPad::B)|(1U<<MagicBoxPad::Back)))key(KEY_EXIT,0);
}
void eMagicBoxApplication::game(const std::string &core,const std::string &path) {
	if(m->busy()||m->recordings()||m->recorder->dueSoon()||m->timeshift()) {
		m->home->showMessage("Oyun açmadan önce kayıt / zaman kaydırma işlemini tamamlayın.");return;
	}
	m->approval.cancel();m->pendingAction={};m->playTimer->stop();
	m->home->setActive(false);
	if(m->onDemand)stopMedia();
	m->navigation->stopService();m->playing.clear();m->connecting.clear();m->previewOwned.clear();m->ready=false;
	fullscreen(false);m->video->hide();
	std::string save;
	struct stat disk{},parent{};
	if(!stat("/media/hdd",&disk)&&!stat("/media",&parent)&&disk.st_dev!=parent.st_dev) {
		std::error_code error;std::filesystem::create_directories("/media/hdd/games/saves",error);
		if(!error)save="/media/hdd/games/saves";
	}
	m->gameNextTab=6;m->gameStandby=false;
	m->pads.close();m->padPrevious={};m->padRepeat={};
	try {
		m->game->start(core, path, save, m->settings.boolean(GameScanlinesSetting),
			m->settings.boolean(GameFpsSetting, true), m->settings.boolean(GameLagSetting, true),
			MagicBoxDrawing::isScartMode(readText("/proc/stb/video/videomode")),
			m->settings.boolean(GameScart60Setting, true), m->settings.boolean(GameScart240pSetting));
		m->home->hide();
		const auto screen=m->game->size();
		m->volume->resize(eSize(320*screen.width()/size().width(),65*screen.height()/size().height()));
		m->volume->move(ePoint((screen.width()-m->volume->size().width())/2,screen.height()-120*screen.height()/size().height()));
	}
	catch(const std::exception &error){m->home->setActive(true);m->home->show();m->home->showMessage(error.what());}
}
void eMagicBoxApplication::media(const std::string &path)
{
	if (path.empty() || path[0] != '/' || !std::filesystem::is_regular_file(path))
		return;
	m->playlist.clear();
	m->playlistIndex = 0;
	const auto extension = std::filesystem::path(path).extension();
	if (extension == ".m3u" || extension == ".e2pls")
	{
		if (std::filesystem::file_size(path) > 1024 * 1024)
			throw std::runtime_error("Oynatma listesi çok büyük.");
		std::istringstream input(readText(path));
		std::string line, title;
		while (std::getline(input, line) && m->playlist.size() < 512)
		{
			while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
				line.pop_back();
			if (line.empty())
				continue;
			if (line.rfind("#EXTINF:", 0) == 0)
			{
				const auto comma = line.find(',');
				title = comma == std::string::npos ? "" : line.substr(comma + 1);
				continue;
			}
			if (line.rfind("#SERVICE ", 0) == 0 && extension == ".e2pls")
				line = line.substr(9);
			else if (line[0] == '#')
				continue;
			eServiceReference reference;
			if (extension == ".e2pls")
				reference = eServiceReference(line);
			else if (line.rfind("http://", 0) == 0 || line.rfind("https://", 0) == 0)
				reference = eServiceReference(eServiceReference::idServiceMP3, 0, line);
			else
			{
				auto file = std::filesystem::path(line);
				if (!file.is_absolute())
					file = std::filesystem::path(path).parent_path() / file;
				std::error_code error;
				if (!std::filesystem::is_regular_file(file, error))
					continue;
				reference =
					eServiceReference(eServiceReference::idServiceMP3, 0, file.lexically_normal().string());
			}
			if (!reference)
				continue;
			if (title.empty())
				title = reference.path.rfind("/", 0) == 0
							? std::filesystem::path(reference.path).filename().string()
							: "Medya " + std::to_string(m->playlist.size() + 1);
			reference.setName(title);
			title.clear();
			m->playlist.push_back(reference);
		}
		if (m->playlist.empty())
			throw std::runtime_error("Listede oynatılabilir medya yok.");
	}
	else
	{
		eServiceReference reference(eServiceReference::idServiceMP3, 0, path);
		reference.setName(m->home->getName());
		m->playlist.push_back(reference);
	}
	playPlaylist(0);
}
void eMagicBoxApplication::playPlaylist(size_t index)
{
	if (index >= m->playlist.size())
		return;
	m->playlistIndex = index;
	auto reference = m->playlist[index];
	if (m->recorder && m->recorder->growingFile(reference.path))
		reference.type = eServiceReference::idDVB;
	m->pendingAction = {};
	m->approvalChangesService = true;
	m->requestedOnDemand = true;
	m->approval.request(reference.toString(), true, false, m->protectedService(reference), m->timeshift());
	approval();
}
void eMagicBoxApplication::checkpointMedia()
{
	if (!m->mediaPath.empty() && m->savedPosition >= 0)
		try
		{
			MagicBox::saveResume(m->mediaPath, m->savedPosition, m->savedLength);
		}
		catch (const std::exception &)
		{
		}
}
void eMagicBoxApplication::stopMedia()
{
	checkpointMedia();
	m->navigation->stopService();
	m->mediaPath.clear();
	m->playlist.clear();
	m->onDemand = false;
	m->playing.clear();
	m->ready = false;
	m->mediaOSD->hide();
	fullscreen(false);
}
void eMagicBoxApplication::updateMedia()
{
	if (!m->onDemand || m->standby)
		return;
	auto service = m->service();
	ePtr<iSeekableService> seek;
	if (!service || service->seek(seek) || !seek)
		return;
	pts_t position = 0, length = 0;
	if (!seek->getPlayPosition(position))
		m->savedPosition = position;
	if (!seek->getLength(length))
		m->savedLength = length;
	m->mediaOSD->position = m->savedPosition;
	m->mediaOSD->length = m->savedLength;
	m->mediaOSD->paused = m->paused;
	if (m->fullscreen && !m->modal && (m->paused || std::chrono::steady_clock::now() < m->mediaInfoUntil))
	{
		m->mediaOSD->show();
		m->mediaOSD->invalidate();
	}
	else
		m->mediaOSD->hide();
	if (!m->resumeOffered && m->resumeAt > 30 * 90000LL && seek->isCurrentlySeekable() && !m->modal)
	{
		m->resumeOffered = true;
		if (m->savedLength > 0 && m->resumeAt >= m->savedLength - 60 * 90000LL)
			return;
		const auto path = m->mediaPath;
		const auto resume = m->resumeAt;
		m->modal = true;
		m->panelKind = "resume";
		m->home->setActive(false);
		m->panel->setPage("Oynatmaya devam et",
						  {action("Kaldığım yerden devam et", "resume"), action("Baştan başlat", "start")});
		m->panel->accepted = {};
		m->panel->selected = [this, seek, path, resume](int index)
		{
			if (m->mediaPath == path)
				seek->seekTo(index == 0 ? resume : 0);
			closePanel();
			m->mediaInfoUntil = std::chrono::steady_clock::now() + std::chrono::seconds(3);
		};
		m->panel->cancelled = [this]() { closePanel(); };
		m->panel->show();
		refreshVideo();
	}
}
void eMagicBoxApplication::parental()
{
	m->modal = true;
	m->home->setActive(false);
	const std::vector<std::pair<std::string, std::string>> booleans = {{"Kapalı", "False"}, {"Açık", "True"}};
	std::string pin = m->settings.get("config.ParentalControl.servicepin.0", "0");
	if (pin.size() < 4)
		pin = std::string(4 - pin.size(), '0') + pin;
	m->panel->setPage(
		"Settings  ›  Ebeveyn kontrolü",
		{choice("Kanal koruması", m->settings.get("config.ParentalControl.configured", "False"),
				"config.ParentalControl.configured", booleans),
		 choice("Ayar koruması", m->settings.get("config.ParentalControl.setuppinactive", "False"),
				"config.ParentalControl.setuppinactive", booleans),
		 entry("PIN", pin, "config.ParentalControl.servicepin.0", true),
		 choice("Ayar menüsü", m->settings.get("config.ParentalControl.config_sections.main_menu", "False"),
				"config.ParentalControl.config_sections.main_menu", booleans),
		 choice("Yaş sınırı", m->settings.get("config.ParentalControl.age", "18"),
				"config.ParentalControl.age",
				{{"Kapalı", "0"}, {"7+", "7"}, {"13+", "13"}, {"16+", "16"}, {"18+", "18"}})},
		"Kaydet");
	m->panel->selected = {};
	m->panel->cancelled = [this]() { closePanel(); };
	m->panel->accepted = [this]()
	{
		const auto rows = m->panel->rows();
		const auto pin = rows[2].value;
		if (pin.size() != 4 ||
			!std::all_of(pin.begin(), pin.end(), [](char c) { return c >= '0' && c <= '9'; }) ||
			((rows[0].value == "True" || rows[1].value == "True") && pin == "0000"))
		{
			m->panel->setMessage("Koruma için 0000 dışında dört haneli bir PIN girin.");
			return;
		}
		try
		{
			std::map<std::string, std::string> changes;
			for (const auto &row : rows)
				changes[row.key] = row.value;
			m->settings.update(changes);
			closePanel();
		}
		catch (const std::exception &error)
		{
			m->panel->setMessage(error.what());
		}
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::audioVideo()
{
	m->modal = true;
	m->home->setActive(false);
	std::vector<std::pair<std::string, std::string>> modes;
	std::istringstream input(readText("/proc/stb/video/videomode_choices"));
	std::string mode;
	while (input >> mode)
		modes.emplace_back(mode == "pal" ? "SCART PAL (50 Hz)" : mode == "ntsc" ? "SCART NTSC (60 Hz)" : mode, mode);
	const auto current = readText("/proc/stb/video/videomode");
	if (modes.empty())
		modes.emplace_back(current, current);
	m->panel->setPage("Settings  ›  Ses ve görüntü",
					  {choice("Görüntü biçimi", current, "video", modes),
					   choice("Ekran oranı", readText("/proc/stb/video/aspect"), "aspect",
							  {{"16:9", "16:9"}, {"4:3", "4:3"}, {"Otomatik", "any"}}),
					   choice("AC3 ses", readText("/proc/stb/audio/ac3"), "ac3",
							  {{"Stereo", "downmix"}, {"HDMI / S/PDIF", "passthrough"}}),
					   choice("Ses değişim adımı", m->settings.get("config.audio.volume_stepsize", "5"),
							  "steps", {{"1", "1"}, {"2", "2"}, {"5", "5"}, {"10", "10"}})},
					  "Kaydet");
	m->panel->selected = {};
	m->panel->cancelled = [this]() { closePanel(); };
	m->panel->accepted = [this]()
	{
		const auto rows = m->panel->rows();
		const auto previous = readText("/proc/stb/video/videomode"),
				   aspect = readText("/proc/stb/video/aspect"), ac3 = readText("/proc/stb/audio/ac3");
		const bool wasScart = MagicBoxDrawing::isScartMode(previous);
		const bool scart = MagicBoxDrawing::isScartMode(rows[0].value);
		const std::string nextAspect = wasScart != scart && rows[1].value == aspect
			? (scart ? "4:3" : "16:9") : rows[1].value;
		const auto rgbBlanking = readText("/proc/stb/avs/0/fb"),
				   slowBlanking = readText("/proc/stb/avs/0/sb"),
				   mode50 = readText("/proc/stb/video/videomode_50hz"),
				   mode60 = readText("/proc/stb/video/videomode_60hz");
		auto revert = [this, previous, aspect, ac3, rgbBlanking, slowBlanking, mode50, mode60]()
		{
			if (!mode50.empty())
				writeProc("/proc/stb/video/videomode_50hz", mode50);
			if (!mode60.empty())
				writeProc("/proc/stb/video/videomode_60hz", mode60);
			writeProc("/proc/stb/video/videomode", previous);
			writeProc("/proc/stb/video/aspect", aspect);
			if (!ac3.empty())
				writeProc("/proc/stb/audio/ac3", ac3);
			if (!rgbBlanking.empty())
				writeProc("/proc/stb/avs/0/fb", rgbBlanking);
			if (!slowBlanking.empty())
				writeProc("/proc/stb/avs/0/sb", slowBlanking);
			updateDisplayLayout();
			audioVideo();
			m->panel->setMessage("Önceki görüntü ayarı geri yüklendi.");
		};
		if (!writeProc("/proc/stb/video/videomode", rows[0].value) ||
			!writeProc("/proc/stb/video/aspect", nextAspect) ||
			(!ac3.empty() && !writeProc("/proc/stb/audio/ac3", rows[2].value)))
		{
			revert();
			return;
		}
		if (scart || wasScart)
			setScartOutput(rows[0].value, nextAspect, m->settings.get("config.av.colorformat", "rgb") == "rgb");
		updateDisplayLayout();
		auto save = [this, rows, nextAspect, scart, revert]()
		{
			try
			{
				m->settings.update(
					{{"config.audio.volume_stepsize", rows[3].value},
					 {"config.magicbox.videomode", rows[0].value},
					 {"config.av.videoport", scart ? "Scart" : "DVI"},
					 {"config.av.aspect", nextAspect},
					 {"config.av.downmix_ac3", rows[2].value == "downmix" ? "True" : "False"}});
				m->avTimer->stop();
				m->avRevert = {};
				closePanel();
			}
			catch (const std::exception &error)
			{
				m->avTimer->stop();
				m->avRevert = {};
				revert();
				m->panel->setMessage(error.what());
			}
		};
		if (rows[0].value == previous)
		{
			save();
			return;
		}
		m->avRevert = revert;
		m->avTimer->start(15000, true);
		m->panelKind = "av-confirm";
		m->panel->setPage("Görüntüyü onaylayın", {action("Yeni görüntü ayarı korunsun mu?", "confirm")},
						  "Koru");
		m->panel->setMessage("15 saniye içinde onaylanmazsa önceki ayara dönülür.");
		m->panel->selected = {};
		m->panel->accepted = save;
		m->panel->cancelled = [this]()
		{
			m->avTimer->stop();
			auto revert = std::move(m->avRevert);
			m->avRevert = {};
			if (revert)
				revert();
		};
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::showInformation()
{
	m->modal = true;
	m->home->setActive(false);
	struct utsname system
	{
	};
	uname(&system);
	struct statvfs disk
	{
	};
	statvfs("/", &disk);
	std::vector<Row> rows;
	auto add = [&](const std::string &label, const std::string &value)
	{
		Row row;
		row.kind = Row::ReadOnly;
		row.label = label;
		row.value = value;
		rows.push_back(row);
	};
	add("Cihaz", "Vu+ Duo / BCM7335");
	add("Magic Box OS", "2.0.0");
	add("Çekirdek", system.release);
	add("Boş alan",
		std::to_string(static_cast<unsigned long long>(disk.f_bavail) * disk.f_frsize / (1024 * 1024)) +
			" MB");
	add("MAC", readText("/sys/class/net/eth0/address"));
	m->panel->setPage("Settings  ›  Cihaz bilgileri", std::move(rows));
	m->panel->selected = {};
	m->panel->accepted = {};
	m->panel->cancelled = [this]() { closePanel(); };
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::tkgs()
{
	m->modal = true;
	m->panelKind = "tkgs";
	m->home->setActive(false);
	m->panel->setPage("Settings  ›  Türksat TKGS",
					  {action("Uydudan oku", "read"), action("Okunan listeyi önizle", "preview"),
					   action("Kanal listesini uygula", "install"),
					   action("Önceki kanal listesine dön", "restore"), action("TKGS ayarları", "options"),
					   action("TKGS kayıt dosyası aç", "capture")});
	m->panel->accepted = {};
	m->panel->cancelled = [this]()
	{
		if (m->tkgs.isBusy())
			m->tkgs.cancel();
		else
			closePanel();
	};
	m->panel->selected = [this](int index)
	{
		if (m->tkgs.isBusy())
			return;
		if (index == 0)
		{
			if (m->recordings())
			{
				m->panel->setMessage("Kayıt sürerken tuner değiştirilemez.");
				return;
			}
			if (!m->tkgs.start(0))
				m->tkgs.start(1);
		}
		else if (index == 4)
		{
			tkgsOptions();
		}
		else if (index == 5)
		{
			m->panelKind = "tkgs-capture";
			m->panel->setPage("TKGS kayıt dosyası", {entry("Dosya yolu", "/media/usb/tkgs.ts", "path")},
							  "Aç");
			m->panel->selected = {};
			m->panel->cancelled = [this]() { tkgs(); };
			m->panel->accepted = [this]()
			{
				const auto path = m->panel->rows()[0].value;
				std::error_code error;
				const auto file = std::filesystem::canonical(path, error);
				if (error || file.string().rfind("/media/", 0) != 0 ||
					!std::filesystem::is_regular_file(file))
				{
					m->panel->setMessage("Medya diskindeki .ts veya bölüm kaydını seçin.");
					return;
				}
				m->tkgs.importCapture(file.string());
				tkgs();
			};
		}
		else if (index == 1)
		{
			eDVBDB::getInstance()->saveServicelist();
			m->tkgs.preview();
		}
		else if (index == 2 || index == 3)
		{
			if (m->recordings())
			{
				m->panel->setMessage("Kayıt sürerken kanal listesi değiştirilemez.");
				return;
			}
			m->panel->setPage("Türksat TKGS",
							  {action(index == 2 ? "Kanal listesi yedeklenip yenisi uygulansın mı?"
												 : "Önceki kanal listesi geri yüklensin mi?",
									  "confirm")},
							  "Onayla");
			m->panel->selected = {};
			m->panel->cancelled = [this]() { tkgs(); };
			m->panel->accepted = [this, index]()
			{
				if (!m->recordings())
				{
					eDVBDB::getInstance()->saveServicelist();
					if (index == 2)
						m->tkgs.install();
					else
						m->tkgs.restore();
					tkgs();
				}
			};
		}
	};
	m->panel->setMessage(m->tkgs.getMessage());
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::configureTuners()
{
	auto sec = eDVBSatelliteEquipmentControl::getInstance();
	if (!sec)
		return;
	sec->clear();
	using SEC = eDVBSatelliteEquipmentControl;
	struct Timing
	{
		int parameter;
		const char *key;
		int fallback;
	};
	const Timing timings[] = {
		{SEC::DELAY_AFTER_CONT_TONE_DISABLE_BEFORE_DISEQC,
		 "delay_after_continuous_tone_disable_before_diseqc", 25},
		{SEC::DELAY_AFTER_FINAL_CONT_TONE_CHANGE, "delay_after_final_continuous_tone_change", 10},
		{SEC::DELAY_AFTER_FINAL_VOLTAGE_CHANGE, "delay_after_final_voltage_change", 10},
		{SEC::DELAY_BETWEEN_DISEQC_REPEATS, "delay_between_diseqc_repeats", 120},
		{SEC::DELAY_AFTER_LAST_DISEQC_CMD, "delay_after_last_diseqc_command", 100},
		{SEC::DELAY_AFTER_TONEBURST, "delay_after_toneburst", 50},
		{SEC::DELAY_AFTER_VOLTAGE_CHANGE_BEFORE_SWITCH_CMDS,
		 "delay_after_change_voltage_before_switch_command", 75},
		{SEC::DELAY_AFTER_ENABLE_VOLTAGE_BEFORE_SWITCH_CMDS,
		 "delay_after_enable_voltage_before_switch_command", 200},
		{SEC::DELAY_BETWEEN_SWITCH_AND_MOTOR_CMD, "delay_between_switch_and_motor_command", 700},
		{SEC::DELAY_AFTER_VOLTAGE_CHANGE_BEFORE_MEASURE_IDLE_INPUTPOWER,
		 "delay_after_voltage_change_before_measure_idle_inputpower", 500},
		{SEC::DELAY_AFTER_ENABLE_VOLTAGE_BEFORE_MOTOR_CMD, "delay_after_enable_voltage_before_motor_command",
		 900},
		{SEC::DELAY_AFTER_MOTOR_STOP_CMD, "delay_after_motor_stop_command", 500},
		{SEC::DELAY_AFTER_VOLTAGE_CHANGE_BEFORE_MOTOR_CMD, "delay_after_voltage_change_before_motor_command",
		 500},
		{SEC::DELAY_BEFORE_SEQUENCE_REPEAT, "delay_before_sequence_repeat", 70},
		{SEC::MOTOR_RUNNING_TIMEOUT, "motor_running_timeout", 360},
		{SEC::MOTOR_COMMAND_RETRIES, "motor_command_retries", 1},
		{SEC::DELAY_AFTER_DISEQC_RESET_CMD, "delay_after_diseqc_reset_cmd", 50},
		{SEC::DELAY_AFTER_DISEQC_PERIPHERIAL_POWERON_CMD, "delay_after_diseqc_peripherial_poweron_cmd", 150},
		{SEC::UNICABLE_DELAY_AFTER_ENABLE_VOLTAGE_BEFORE_SWITCH_CMDS,
		 "unicable_delay_after_enable_voltage_before_switch_command", 200},
		{SEC::UNICABLE_DELAY_AFTER_VOLTAGE_CHANGE_BEFORE_SWITCH_CMDS,
		 "unicable_delay_after_change_voltage_before_switch_command", 75},
		{SEC::UNICABLE_DELAY_AFTER_LAST_DISEQC_CMD, "unicable_delay_after_last_diseqc_command", 150}};
	for (const auto &timing : timings)
		SEC::setParam(
			timing.parameter,
			std::clamp(m->settings.integer("config.sec." + std::string(timing.key), timing.fallback), 0,
					   9999));
	ePtr<eDVBResourceManager> resources;
	eDVBResourceManager::getInstance(resources);
	for (int slot = 0; slot < 2; ++slot)
	{
		auto prefix = "config.Nims." + std::to_string(slot) + ".";
		const auto mode = m->settings.get(prefix + "configMode", "simple");
		if (resources)
			resources->setNativeFrontendSlotInformation(slot, "BCM7335 DVB-S2 NIM (internal)",
														mode != "nothing", true, slot);
		if (mode == "nothing")
			continue;
		if (mode == "loopthrough")
		{
			sec->setTunerLinked(slot, m->settings.integer(prefix + "connectedTo", 0));
			continue;
		}
		if (mode == "satposdepends")
		{
			sec->setTunerDepends(slot, m->settings.integer(prefix + "connectedTo", 0));
			continue;
		}
		if (mode != "simple" && mode != "equal")
			throw std::runtime_error(
				"Kayıtlı gelişmiş tuner ayarı bu native sürümde henüz desteklenmiyor; ayarlar korundu.");
		if (mode == "equal")
		{
			const auto other = m->settings.integer(prefix + "connectedTo", 0);
			if (other < 0 || other >= 2 || other == slot)
				throw std::runtime_error("Eş tuner bağlantısı geçersiz; ayarlar korundu.");
			prefix = "config.Nims." + std::to_string(other) + ".";
			if (m->settings.get(prefix + "configMode", "simple") != "simple")
				throw std::runtime_error("Eş tuner için basit bağlantı ayarı gerekli; ayarlar korundu.");
		}
		std::vector<std::string> ports = {"A"};
		const auto diseqc = m->settings.get(prefix + "diseqcMode", "single");
		if (diseqc == "diseqc_a_b")
			ports = {"A", "B"};
		else if (diseqc == "diseqc_a_b_c_d")
			ports = {"A", "B", "C", "D"};
		for (size_t port = 0; port < ports.size(); ++port)
		{
			const int satellite = m->settings.integer(prefix + "diseqc" + ports[port], 420);
			if (satellite < 0 || satellite >= 3600)
				continue;
			sec->addLNB();
			sec->setLNBSlotMask(1 << slot);
			sec->setLNBNum(static_cast<int>(port) + 1);
			sec->setLNBLOFL(9750000);
			sec->setLNBLOFH(10600000);
			sec->setLNBThreshold(11700000);
			sec->setDiSEqCMode(ports.size() > 1 ? eDVBSatelliteDiseqcParameters::V1_0
												: eDVBSatelliteDiseqcParameters::NONE);
			sec->setCommittedCommand(ports.size() > 1 ? static_cast<int>(port)
													  : eDVBSatelliteDiseqcParameters::SENDNO);
			sec->addSatellite(satellite);
			sec->setVoltageMode(0);
			sec->setToneMode(0);
		}
	}
}
bool eMagicBoxApplication::key(int code, int flags)
{
	try
	{
		return dispatchKey(code, flags);
	}
	catch (const std::exception &error)
	{
		if (m->modal)
			m->panel->setMessage(error.what());
		else
			m->home->setPlaybackState(false, error.what());
		return true;
	}
}
bool eMagicBoxApplication::dispatchKey(int code, int flags)
{
	if (flags & eRCKey::flagAscii)
	{
		if (code < '0' || code > '9')
			return false;
		code = code == '0' ? KEY_0 : KEY_1 + code - '1';
		flags &= ~eRCKey::flagAscii;
	}
	if(m->gamepadPanel->isVisible() && code!=KEY_VOLUMEUP && code!=KEY_VOLUMEDOWN && code!=KEY_MUTE && code!=KEY_POWER)
		return m->gamepadPanel->key(code,flags);
	if(m->game && m->game->active() && code!=KEY_VOLUMEUP && code!=KEY_VOLUMEDOWN && code!=KEY_MUTE) {
		if(!(flags&eRCKey::flagBreak)) {
			if(code==KEY_POWER){m->gameStandby=true;m->game->stop();return true;}
			if(code==KEY_NEXT||code==KEY_PREVIOUS||code==KEY_MENU) {
				m->gameNextTab=code==KEY_MENU?4:MagicBoxDrawing::adjacentTab(6,code==KEY_NEXT?1:-1);m->game->stop();return true;
			}
		}
		return m->game->key(code,flags);
	}

	if (flags & (eRCKey::flagBreak | eRCKey::flagLong))
		return true;
	if ((flags & eRCKey::flagRepeat) && code != KEY_UP && code != KEY_DOWN && code != KEY_LEFT &&
		code != KEY_RIGHT && code != KEY_VOLUMEUP && code != KEY_VOLUMEDOWN)
		return true;
	if (m->onDemand)
		m->mediaInfoUntil = std::chrono::steady_clock::now() + std::chrono::seconds(3);
	if (code == KEY_POWER)
	{
		standby(!m->standby);
		return true;
	}
	if (m->standby)
		return true;
	if (code == KEY_VOLUMEUP || code == KEY_VOLUMEDOWN || code == KEY_MUTE)
	{
		auto volume = eDVBVolumecontrol::getInstance();
		volume->setVolumeSteps(m->settings.integer("config.audio.volume_stepsize", 5));
		if (code == KEY_VOLUMEUP)
			volume->volumeUp();
		else if (code == KEY_VOLUMEDOWN)
			volume->volumeDown();
		else
			volume->volumeToggleMute();
		m->volume->show();
		m->volume->invalidate();
		m->volumeTimer->start(1800, true);
		return true;
	}
	if (m->modal)
	{
		const bool handled = m->panel->key(code, flags);
		refreshFrontPanel();
		return handled;
	}
	if (code == KEY_AUDIO)
	{
		audioTracks();
		return true;
	}
	if (code == KEY_SUBTITLE)
	{
		subtitles();
		return true;
	}
	if (code == KEY_RECORD)
	{
		recordings();
		return true;
	}
	if (!m->onDemand && (code == KEY_PAUSE || code == KEY_PLAYPAUSE || code == KEY_PLAY))
	{
		auto service = m->service();
		ePtr<iTimeshiftService> timeshift;
		ePtr<iPauseableService> pause;
		if (service && !service->timeshift(timeshift) && timeshift)
		{
			if (!timeshift->isTimeshiftEnabled() && timeshift->startTimeshift())
				return true;
			if (!timeshift->isTimeshiftActive())
				timeshift->activateTimeshift();
			if (!service->pause(pause) && pause)
			{
				m->paused = code == KEY_PLAY ? false : !m->paused;
				if (m->paused)
					pause->pause();
				else
					pause->unpause();
			}
		}
		return true;
	}
	if (m->onDemand && m->fullscreen)
	{
		if (code == KEY_MENU || code == KEY_NEXT || code == KEY_PREVIOUS)
		{
			stopMedia();
			m->home->handleAction(code == KEY_MENU	 ? eMagicBoxHome::settings
								  : code == KEY_NEXT ? eMagicBoxHome::nextTab
													 : eMagicBoxHome::previousTab);
			return true;
		}
		if (code == KEY_INFO || code == KEY_OK)
		{
			updateMedia();
			return true;
		}
		if (code == KEY_LEFT || code == KEY_RIGHT)
		{
			auto service = m->service();
			ePtr<iSeekableService> seek;
			if (service && !service->seek(seek) && seek)
				seek->seekRelative(code == KEY_RIGHT ? 1 : -1, 30 * 90000LL);
			updateMedia();
			return true;
		}

		if (code == KEY_PLAYPAUSE || code == KEY_PAUSE || code == KEY_PLAY)
		{
			auto service = m->service();
			ePtr<iPauseableService> pause;
			if (service && !service->pause(pause) && pause)
			{
				m->paused = code == KEY_PLAY ? false : !m->paused;
				if (m->paused)
					pause->pause();
				else
					pause->unpause();
			}
			return true;
		}
		if (code >= KEY_1 && code <= KEY_9)
		{
			const int number = code - KEY_1 + 1;
			const int seconds = number <= 3 ? 15 : number <= 6 ? 60 : 300;
			const int direction = (number % 3 == 0) ? 1 : (number % 3 == 1) ? -1 : 0;
			auto service = m->service();
			ePtr<iSeekableService> seek;
			if (direction && service && !service->seek(seek) && seek)
				seek->seekRelative(direction, static_cast<pts_t>(seconds) * 90000);
			return true;
		}
		if (code == KEY_UP || code == KEY_DOWN || code == KEY_EXIT || code == KEY_STOP)
		{
			stopMedia();
			return true;
		}
	}
	int digit = code == KEY_0 ? 0 : code >= KEY_1 && code <= KEY_9 ? code - KEY_1 + 1 : -1;
	constexpr std::array<int, 10> keypad = {KEY_KP0, KEY_KP1, KEY_KP2, KEY_KP3, KEY_KP4,
		KEY_KP5, KEY_KP6, KEY_KP7, KEY_KP8, KEY_KP9};
	const auto key = std::find(keypad.begin(), keypad.end(), code);
	if (key != keypad.end()) digit = int(key - keypad.begin());
	if (digit >= 0)
	{
		m->home->enterDigit(digit);
		return true;
	}
	int action = -1;
	switch (code)
	{
	case KEY_UP:
		action = eMagicBoxHome::moveUp;
		break;
	case KEY_DOWN:
		action = eMagicBoxHome::moveDown;
		break;
	case KEY_LEFT:
		action = eMagicBoxHome::pageUp;
		break;
	case KEY_RIGHT:
		action = eMagicBoxHome::pageDown;
		break;
	case KEY_PREVIOUS:
		action = eMagicBoxHome::previousTab;
		break;
	case KEY_NEXT:
		action = eMagicBoxHome::nextTab;
		break;
	case KEY_OK:
	case KEY_ENTER:
	case KEY_KPENTER:
		action = eMagicBoxHome::select;
		break;
	case KEY_EXIT:
	case KEY_ESC:
	case KEY_RED:
		action = eMagicBoxHome::back;
		break;
	case KEY_MENU:
		action = eMagicBoxHome::settings;
		break;
	case KEY_YELLOW:
		action = eMagicBoxHome::favorite;
		break;
	case KEY_GREEN:
		action = eMagicBoxHome::refresh;
		break;
	case KEY_BLUE:
		action = eMagicBoxHome::radioProvinces;
		break;
	default:
		break;
	}
	if (action >= 0)
		m->home->handleAction(action);
	return true;
}
void eMagicBoxApplication::standby(bool enabled)
{
	if (m->standby == enabled)
		return;
	if (enabled && m->timeshift())
	{
		m->pendingAction = [this]() { standby(true); };
		m->approvalChangesService = true;
		m->approval.request("native-standby", false, false, false, true);
		approval();
		return;
	}

	if (enabled)
	{
		if (m->busy())
			return;
		m->approval.cancel();
		m->pendingAction = {};
		m->home->setActive(false);
		m->navigation->getCurrentServiceReference(m->standbyService);
		checkpointMedia();
		m->navigation->stopService();
		m->playing.clear();
		m->ready = false;
		m->standbyMuted = eDVBVolumecontrol::getInstance()->isMuted();
		eDVBVolumecontrol::getInstance()->volumeMute();
		if (access("/proc/stb/avs/0/standby", F_OK) == 0)
			writeProc("/proc/stb/avs/0/standby", "1");
		m->standby = true;
		refreshFrontPanel();
		hide();
	}
	else
	{
		if (access("/proc/stb/avs/0/standby", F_OK) == 0)
			writeProc("/proc/stb/avs/0/standby", "0");
		m->standby = false;
		if (!m->standbyMuted)
			eDVBVolumecontrol::getInstance()->volumeUnMute();
		show();
		m->home->setActive(!m->modal);
		if (m->standbyService)
		{
			m->pendingAction = {};
			m->approvalChangesService = true;
			m->approval.request(m->standbyService.toString(), m->fullscreen, false,
								m->protectedService(m->standbyService), false);
			approval();
		}
		refreshVideo();
	}
}
void eMagicBoxApplication::power()
{
	m->modal = true;
	m->home->setActive(false);
	m->panel->setPage("Settings  ›  Bekleme / yeniden başlat",
					  {action("Bekleme", "standby"), action("Magic Box'u yeniden başlat", "gui"),
					   action("Cihazı yeniden başlat", "reboot"), action("Cihazı kapat", "shutdown")});
	m->panel->accepted = {};
	m->panel->cancelled = [this]() { closePanel(); };
	m->panel->selected = [this](int index)
	{
		if (m->busy() || (index != 0 && (m->recordings() || m->recorder->dueSoon())))
		{
			m->panel->setMessage("Devam eden veya yaklaşan kayıt ya da işlem tamamlanana kadar bekleyin.");
			return;
		}
		if (index == 0)
		{
			closePanel();
			standby(true);
			return;
		}
		const auto label = m->panel->rows()[index].label;
		m->panel->setPage(label, {action("İşlem yapılsın mı?", "confirm")}, "Onayla");
		m->panel->selected = {};
		m->panel->cancelled = [this]() { power(); };
		m->panel->accepted = [this, index]()
		{
			if (!m->recordings() && !m->recorder->dueSoon() && !m->busy())
			{
				if (index == 3 && m->recorder)
				{
					const auto next = m->recorder->nextWakeup();
					bool written = writeProc("/proc/stb/fp/wakeup_time", std::to_string(next));
					if (!written)
					{
						int fd = open("/dev/dbox/fp0", O_WRONLY | O_CLOEXEC);
						if (fd >= 0)
						{
							unsigned long value = static_cast<unsigned long>(next);
							written = ioctl(fd, 6, &value) == 0;
							close(fd);
						}
					}
					if (next && !written)
					{
						m->panel->setMessage(
							"Kayıt için otomatik uyanma ayarlanamadı; cihaz açık bırakıldı.");
						return;
					}
				}
				quitMainloop(index == 1 ? 3 : index == 2 ? 2 : 1);
			}
		};
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::recordings()
{
	m->modal = true;
	m->panelKind = "recordings";
	m->home->setActive(false);
	std::vector<Row> rows{action("Şimdiki kanalı kaydet", "new")};
	const auto timers = m->recorder->timers();
	for (const auto &timer : timers)
	{
		auto row = action(timer.name, "timer");
		tm when{};
		localtime_r(&timer.begin, &when);
		char text[40];
		strftime(text, sizeof(text), "%d.%m %H:%M", &when);
		row.value = std::string(timer.active	 ? "Kayıt sürüyor  "
								: timer.disabled ? "Kapalı  "
												 : "Planlandı  ") +
					text;
		rows.push_back(row);
	}
	m->panel->setPage("Settings  ›  Kayıtlar", std::move(rows));
	m->panel->accepted = {};
	m->panel->cancelled = [this]() { closePanel(); };
	m->panel->selected = [this](int index)
	{
		if (index == 0)
		{
			m->panelKind = "recordings-new";
			m->panel->setPage("Kayıt süresi",
							  {choice("Süre", "60", "duration",
									  {{"15 dakika", "15"},
									   {"30 dakika", "30"},
									   {"1 saat", "60"},
									   {"2 saat", "120"},
									   {"3 saat", "180"}})},
							  "Kaydı başlat");
			m->panel->selected = {};
			m->panel->cancelled = [this]() { recordings(); };
			m->panel->accepted = [this]()
			{
				try
				{
					m->recorder->recordNow(std::stoi(m->panel->rows()[0].value));
					recordings();
				}
				catch (const std::exception &error)
				{
					m->panel->setMessage(error.what());
				}
			};
		}
		else
		{
			const size_t selected = static_cast<size_t>(index - 1);
			const auto timers = m->recorder->timers();
			if (selected >= timers.size())
				return;
			m->panelKind = "recordings-edit";
			m->panel->setPage(
				timers[selected].name,
				{action(timers[selected].active ? "Kayıt durdurulsun mu?" : "Zamanlayıcı kaldırılsın mı?",
						"confirm")},
				"Onayla");
			m->panel->selected = {};
			m->panel->cancelled = [this]() { recordings(); };
			m->panel->accepted = [this, selected]()
			{
				try
				{
					m->recorder->stopOrRemove(selected);
					recordings();
				}
				catch (const std::exception &error)
				{
					m->panel->setMessage(error.what());
				}
			};
		}
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::network()
{
	m->modal = true;
	m->panelKind = "network";
	m->home->setActive(false);
	std::string address, mask, gateway, dns;
	bool dhcp = true;
	ifaddrs *interfaces = nullptr;
	if (getifaddrs(&interfaces) == 0)
	{
		for (auto item = interfaces; item; item = item->ifa_next)
			if (item->ifa_addr && std::string(item->ifa_name) == "eth0" &&
				item->ifa_addr->sa_family == AF_INET)
			{
				char bytes[INET_ADDRSTRLEN];
				inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(item->ifa_addr)->sin_addr, bytes,
						  sizeof(bytes));
				address = bytes;
				if (item->ifa_netmask)
				{
					inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(item->ifa_netmask)->sin_addr, bytes,
							  sizeof(bytes));
					mask = bytes;
				}
			}
		freeifaddrs(interfaces);
	}
	std::istringstream config(readText("/etc/network/interfaces"));
	std::string line;
	while (std::getline(config, line))
	{
		std::istringstream fields(line);
		std::string command, name, family, method;
		fields >> command >> name >> family >> method;
		if (command == "iface" && name == "eth0" && family == "inet")
			dhcp = method == "dhcp";
	}
	std::istringstream routes(readText("/proc/net/route"));
	while (std::getline(routes, line))
	{
		std::istringstream fields(line);
		std::string name, destination, next;
		fields >> name >> destination >> next;
		if (name == "eth0" && destination == "00000000")
		{
			in_addr value{};
			try
			{
				value.s_addr = std::stoul(next, nullptr, 16);
			}
			catch (const std::exception &)
			{
				continue;
			}
			char bytes[INET_ADDRSTRLEN];
			if (inet_ntop(AF_INET, &value, bytes, sizeof(bytes)))
				gateway = bytes;
			break;
		}
	}
	std::istringstream resolv(readText("/etc/resolv.conf"));
	while (std::getline(resolv, line))
	{
		std::istringstream fields(line);
		std::string key, value;
		fields >> key >> value;
		in_addr parsed{};
		if (key == "nameserver" && inet_pton(AF_INET, value.c_str(), &parsed) == 1)
		{
			dns = value;
			break;
		}
	}
	m->panel->setPage("Settings  ›  Ağ",
					  {choice("Adres alımı", dhcp ? "dhcp" : "static", "mode",
							  {{"Otomatik (DHCP)", "dhcp"}, {"Elle", "static"}}),
					   entry("IP adresi", address, "address"), entry("Ağ maskesi", mask, "netmask"),
					   entry("Ağ geçidi", gateway, "gateway"), entry("DNS", dns, "dns-nameservers")},
					  "Uygula");
	m->panel->selected = {};
	m->panel->cancelled = [this]() { closePanel(); };
	m->panel->accepted = [this]()
	{
		if (m->busy())
		{
			m->panel->setMessage("Devam eden işlemin tamamlanmasını bekleyin.");
			return;
		}
		const auto fields = m->panel->rows();
		const bool automatic = fields[0].value == "dhcp";
		if (!automatic)
		{
			for (size_t i = 1; i < fields.size(); ++i)
			{
				in_addr address{};
				if ((i <= 2 || !fields[i].value.empty()) &&
					inet_pton(AF_INET, fields[i].value.c_str(), &address) != 1)
				{
					m->panel->setMessage("IP, ağ maskesi, ağ geçidi ve DNS değerlerini kontrol edin.");
					return;
				}
			}
		}
		const auto previous = readText("/etc/network/interfaces");
		std::istringstream input(previous);
		std::vector<std::string> lines;
		std::string line;
		while (std::getline(input, line))
			lines.push_back(line);
		std::string next;
		bool replaced = false, inEth0 = false, hasAuto = false;
		for (const auto &line : lines)
		{
			std::istringstream values(line);
			std::string type, name, family;
			values >> type >> name >> family;
			if ((type == "auto" || type == "allow-hotplug") && name == "eth0")
				hasAuto = true;
			if (type == "iface")
				inEth0 = name == "eth0" && family == "inet";
			if (inEth0 && type == "iface")
			{
				next += "iface eth0 inet " + fields[0].value + "\n";
				replaced = true;
				if (!automatic)
					for (size_t i = 1; i < fields.size(); ++i)
						if (!fields[i].value.empty())
							next += "\t" + fields[i].key + " " + fields[i].value + "\n";
			}
			else if (inEth0 && (type == "address" || type == "netmask" || type == "gateway" ||
								type == "dns-nameservers"))
				continue;
			else
				next += line + "\n";
		}
		if (!hasAuto)
			next += "auto eth0\n";
		if (!replaced)
		{
			next += "iface eth0 inet " + fields[0].value + "\n";
			if (!automatic)
				for (size_t i = 1; i < fields.size(); ++i)
					if (!fields[i].value.empty())
						next += "\t" + fields[i].key + " " + fields[i].value + "\n";
		}
		try
		{
			MagicBox::writeFileAtomic("/etc/network/interfaces", next, 0644);
		}
		catch (const std::exception &error)
		{
			m->panel->setMessage(error.what());
			return;
		}
		m->panel->accepted = {};
		m->panel->setMessage("Ağ ayarları uygulanıyor…");
		m->command.run(
			{{"/sbin/ifdown", "eth0"}, {"/sbin/ifup", "eth0"}},
			[this, previous, next](MagicBox::Command::Result result)
			{
				if (result.status)
				{
					try
					{
						auto current = readText("/etc/network/interfaces");
						auto expected = next;
						while (!expected.empty() && (expected.back() == '\n' || expected.back() == '\r'))
							expected.pop_back();
						if (current == expected)
							MagicBox::writeFileAtomic("/etc/network/interfaces", previous + "\n", 0644);
					}
					catch (const std::exception &)
					{
					}
					m->command.run(
						{{"/sbin/ifup", "eth0"}},
						[this](MagicBox::Command::Result)
						{
							if (m->modal && m->panelKind == "network")
							{
								network();
								m->panel->setMessage(
									"Yeni ayarlar uygulanamadı; ağ yapılandırmasını kontrol edin.");
							}
						},
						60);
				}
				else if (m->modal && m->panelKind == "network")
				{
					network();
					m->panel->setMessage("Ağ ayarları uygulandı.");
				}
			},
			90);
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::chooseDisk(std::function<void(std::string)> selected)
{
	std::vector<Row> rows;
	for (const auto &file : std::filesystem::directory_iterator("/media"))
	{
		std::error_code error;
		const auto directory = std::filesystem::canonical(file.path(), error);
		if (error || !file.is_directory() || directory == "/" || file.path().filename() == "net")
			continue;
		struct statvfs disk
		{
		};
		if (statvfs(directory.c_str(), &disk) < 0 || (disk.f_flag & ST_RDONLY) || !disk.f_bavail ||
			access(directory.c_str(), W_OK))
			continue;
		auto row = action(file.path().filename().string(), directory.string());
		row.value =
			std::to_string(static_cast<unsigned long long>(disk.f_bavail) * disk.f_frsize / (1024 * 1024)) +
			" MB boş";
		rows.push_back(row);
	}
	m->modal = true;
	m->panelKind = "disk";
	m->home->setActive(false);
	m->panel->setPage("Medya diski seçin", std::move(rows));
	if (m->panel->rows().empty())
		m->panel->setMessage("Yazılabilir bir USB disk bağlayın.");
	m->panel->accepted = {};
	m->panel->cancelled = [this]() { imageTools(); };
	m->panel->selected = [this, selected](int index)
	{
		const auto rows = m->panel->rows();
		if (index >= 0 && static_cast<size_t>(index) < rows.size())
			selected(rows[index].key);
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::imageTools()
{
	m->modal = true;
	m->panelKind = "image-tools";
	m->home->setActive(false);
	m->panel->setPage("Settings  ›  İmajlar ve yedekleme", {action("Magic Box imajları", "images"),
															action("Şifreli ayar yedeği oluştur", "backup"),
															action("Ayar yedeğini geri yükle", "restore")});
	m->panel->accepted = {};
	m->panel->cancelled = [this]() { closePanel(); };
	m->panel->selected = [this](int index)
	{
		if (m->busy())
		{
			m->panel->setMessage("Devam eden işlemin bitmesini bekleyin.");
			return;
		}
		if (index == 0)
		{
			imageCatalog();
			m->panel->setMessage("İmaj listesi alınıyor…");
			m->images.load();
		}
		else
			backup(index == 2);
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::imageCatalog()
{
	m->modal = true;
	m->panelKind = "images-catalog";
	m->home->setActive(false);
	std::vector<Row> rows;
	for (const auto &image : m->catalog)
	{
		auto row = action(image.name, "image");
		row.value = image.compatible ? std::to_string(image.bytes / (1024 * 1024)) + " MB" : "Önceki sürüm";
		rows.push_back(row);
	}
	m->panel->setPage("Magic Box  ›  İmajlar", std::move(rows));
	m->panel->accepted = {};
	m->panel->cancelled = [this]() { imageTools(); };
	m->panel->selected = [this](int index)
	{
		if (index < 0 || static_cast<size_t>(index) >= m->catalog.size())
			return;
		const auto image = m->catalog[index];
		if (!image.compatible)
		{
			m->panel->setMessage("Bu imaj C++ Magic Box sürümüyle uyumlu değil.");
			return;
		}
		chooseDisk(
			[this, image](std::string directory)
			{
				m->panelKind = "image-download";
				m->panel->setPage(image.name, {action("İmaj diske indirilsin mi?", "confirm")}, "İndir");
				m->panel->setMessage(image.notes);
				m->panel->selected = {};
				m->panel->cancelled = [this]()
				{
					if (m->download.busy())
					{
						m->download.cancel();
						m->panel->setMessage("İndirme iptal ediliyor…");
					}
					else
						imageCatalog();
				};
				m->panel->accepted = [this, image, directory]()
				{
					if (m->busy())
						return;
					if (m->download.start(image, directory,
										  [this](MagicBox::ImageDownload::Result result)
										  {
											  if (!m->modal || m->panelKind != "image-download")
												  return;
											  m->panel->accepted = {};
											  m->panel->cancelled = [this]() { imageCatalog(); };
											  m->panel->setMessage(result.passed
																	   ? "İmaj doğrulandı ve kaydedildi: " +
																			 result.path
																	   : result.error);
										  }))
					{
						m->panel->accepted = {};
						m->panel->setMessage("İmaj indiriliyor…");
					}
				};
			});
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::backup(bool restore)
{
	if (m->busy() || m->recordings() || m->recorder->dueSoon() || m->timeshift())
	{
		m->panel->setMessage(
			"Yedekleme için kayıt, zaman kaydırma veya devam eden işlemin bitmesini bekleyin.");
		return;
	}
	chooseDisk(
		[this, restore](std::string directory)
		{
			if (!restore)
			{
				backupPassword(directory, false);
				return;
			}
			std::vector<Row> rows;
			const auto folder = std::filesystem::path(directory) / "magicbox-backups";
			if (std::filesystem::is_directory(folder))
				for (const auto &file : std::filesystem::directory_iterator(folder))
					if (!file.is_symlink() && file.is_regular_file() && file.path().extension() == ".mbx")
						rows.push_back(action(file.path().filename().string(), file.path().string()));
			m->panelKind = "backup-list";
			m->panel->setPage("Geri yüklenecek yedek", std::move(rows));
			if (m->panel->rows().empty())
				m->panel->setMessage("Bu diskte Magic Box ayar yedeği yok.");
			m->panel->accepted = {};
			m->panel->cancelled = [this]() { imageTools(); };
			m->panel->selected = [this](int index)
			{
				const auto rows = m->panel->rows();
				if (index >= 0 && static_cast<size_t>(index) < rows.size())
					backupPassword(rows[index].key, true);
			};
		});
}
void eMagicBoxApplication::backupPassword(const std::string &path, bool restore)
{
	m->panelKind = "backup-password";
	m->panel->setPage(restore ? "Ayar yedeğini geri yükle" : "Şifreli ayar yedeği",
					  {entry("Yedek parolası", "", "password", true)}, restore ? "Geri yükle" : "Yedekle");
	m->panel->setMessage(restore ? "Ayarlar geri yüklendikten sonra Magic Box yeniden başlayacak."
								 : "Hesaplar, favoriler ve kanal listesi bu parola ile şifrelenir.");
	m->panel->selected = {};
	m->panel->cancelled = [this]()
	{
		if (!m->task.busy())
			imageTools();
	};
	m->panel->accepted = [this, path, restore]()
	{
		if (m->busy() || m->recordings() || m->recorder->dueSoon() || m->timeshift())
		{
			m->panel->setMessage("Devam eden kayıt veya işlem tamamlanmalı.");
			return;
		}
		const auto password = m->panel->rows()[0].value;
		if (password.size() < 6)
		{
			m->panel->setMessage("Parola en az 6 karakter olmalı.");
			return;
		}
		m->panelKind = "backup-working";
		m->panel->setPage(restore ? "Yedek geri yükleniyor" : "Yedek oluşturuluyor", {});
		m->panel->accepted = {};
		m->panel->cancelled = {};
		m->task.run(
			[path, password, restore]()
			{
				if (restore)
				{
					MagicBox::restoreBackup(path, password);
					return std::string();
				}
				return MagicBox::createBackup(path, password);
			},
			[this, restore](MagicBox::Task::Result result)
			{
				if (result.error.empty() && restore)
				{
					quitMainloop(3);
					return;
				}
				if (m->modal && m->panelKind == "backup-working")
				{
					m->panel->setMessage(result.error.empty() ? "Yedek kaydedildi: " + result.value
															  : result.error);
					m->panel->cancelled = [this]() { imageTools(); };
				}
			});
	};
}
void eMagicBoxApplication::updates(bool refresh)
{
	m->modal = true;
	m->panelKind = "updates";
	m->home->setActive(false);
	m->panel->setPage("Settings  ›  Yazılım güncelleme",
					  {action("Magic Box güncellemelerini kontrol et", "check")});
	m->panel->accepted = {};
	m->panel->cancelled = [this]()
	{
		if (!m->command.busy())
			closePanel();
	};
	m->panel->selected = [this](int) { updates(true); };
	m->panel->show();
	refreshVideo();
	if (!refresh)
		return;
	if (m->busy() || m->recordings() || m->recorder->dueSoon() || m->timeshift())
	{
		m->panel->setMessage("Devam eden kayıt veya işlem tamamlanmalı.");
		return;
	}
	// A dedicated opkg configuration cannot fall back to a third-party feed.
	std::string config =
		"dest root /\noption lists_dir /var/lib/opkg/lists\noption cache_dir /tmp/magicbox-opkg\n";
	const auto arches = readText("/etc/opkg/arch.conf");
	std::istringstream input(arches);
	std::string line;
	while (std::getline(input, line))
	{
		std::istringstream fields(line);
		std::string key, arch;
		int priority = 0;
		fields >> key >> arch >> priority;
		if (key == "arch" && !arch.empty() &&
			std::all_of(arch.begin(), arch.end(),
						[](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-'; }) &&
			priority >= 0 && priority <= 1000)
			config += "arch " + arch + " " + std::to_string(priority) + "\n";
	}
	if (arches.empty())
		config += "arch all 1\narch mips32el 10\narch vuduo 20\n";
	std::istringstream feeds(readText("/etc/opkg/magicbox-feed.conf"));
	int count = 0;
	while (std::getline(feeds, line))
	{
		std::istringstream fields(line);
		std::string type, name, url;
		fields >> type >> name >> url;
		if (type == "src/gz" && name.rfind("magicbox", 0) == 0 &&
			url.rfind("https://45.87.174.241:8448/feeds/", 0) == 0 && MagicBox::trustedImageURL(url))
		{
			config += "src/gz " + name + " " + url + "\n";
			++count;
		}
	}
	if (!count)
	{
		m->panel->setMessage("Magic Box güncelleme kaynağı bulunamadı.");
		return;
	}
	const std::string path = "/tmp/magicbox-native-control/update.conf";
	MagicBox::writeFileAtomic(path, config, 0600);
	m->panel->selected = {};
	m->panel->setMessage("Güncellemeler kontrol ediliyor…");
	m->command.run(
		{{"/usr/bin/opkg", "--conf", path, "update"}, {"/usr/bin/opkg", "--conf", path, "list-upgradable"}},
		[this, path](MagicBox::Command::Result result)
		{
			if (!m->modal || m->panelKind != "updates")
				return;
			if (result.status)
			{
				m->panel->setMessage("Güncelleme kaynağına ulaşılamadı. Daha sonra yeniden deneyin.");
				m->panel->selected = [this](int) { updates(true); };
				return;
			}
			std::vector<std::string> packages;
			bool nativeCore = false;
			std::vector<Row> rows;
			std::istringstream input(result.output);
			std::string line;
			while (std::getline(input, line))
			{
				std::istringstream fields(line);
				std::string package, dash, current, available;
				fields >> package >> dash >> current >> dash >> available;
				if (dash != "-" || available.empty() ||
					!std::all_of(package.begin(), package.end(), [](unsigned char c)
								 { return std::isalnum(c) || c == '+' || c == '.' || c == '-'; }))
					continue;
				if (package == "enigma2")
				{
					const auto marker = available.find(".magicbox");
					if (marker != std::string::npos)
					{
						const auto revision = available.substr(marker + 9);
						char *end = nullptr;
						long value = strtol(revision.c_str(), &end, 10);
						nativeCore = end != revision.c_str() && value >= 10;
					}
				}
				packages.push_back(package);
				auto row = action(package, "package");
				row.value = available;
				rows.push_back(row);
			}
			if (packages.empty())
			{
				m->panel->setMessage("Magic Box güncel.");
				m->panel->selected = [this](int) { updates(true); };
				return;
			}
			if (!nativeCore)
			{
				m->panel->setMessage("Bu kaynakta henüz C++ Magic Box güncellemesi yok.");
				m->panel->selected = [this](int) { updates(true); };
				return;
			}
			m->panel->setPage("Magic Box güncellemeleri", std::move(rows), "Güncelle");
			m->panel->setMessage("Güncelleme sonrası Magic Box yeniden başlatılmalı.");
			m->panel->selected = {};
			m->panel->accepted = [this, path, packages]()
			{
				if (m->busy() || m->recordings() || m->recorder->dueSoon() || m->timeshift())
				{
					m->panel->setMessage("Devam eden kayıt veya işlem tamamlanmalı.");
					return;
				}
				MagicBox::Command::Arguments command = {"/usr/bin/opkg", "--conf", path, "upgrade"};
				command.insert(command.end(), packages.begin(), packages.end());
				m->panel->accepted = {};
				m->panel->cancelled = {};
				m->panel->setMessage("Güncelleme kuruluyor…");
				m->command.run(
					{command},
					[this](MagicBox::Command::Result result)
					{
						if (m->modal && m->panelKind == "updates")
						{
							m->panel->setMessage(
								result.status ? "Güncelleme tamamlanamadı. Cihazı yeniden başlatmadan "
												"ayarları kontrol edin."
											  : "Güncelleme tamamlandı. Magic Box'u yeniden başlatın.");
							m->panel->cancelled = [this]() { closePanel(); };
						}
					},
					1800);
			};
		});
}
void eMagicBoxApplication::commonInterface(int slot)
{
	auto ci = eDVBCI_UI::getInstance();
	if (!ci)
		return;
	m->modal = true;
	m->panelKind = "ci";
	m->home->setActive(false);
	if (slot < 0)
	{
		std::vector<Row> rows;
		for (int i = 0; i < 2; ++i)
		{
			auto row = action("CI " + std::to_string(i + 1), std::to_string(i));
			row.value = ci->getState(i) > 0 ? ci->getAppName(i) : "Modül yok";
			rows.push_back(row);
		}
		m->panel->setPage("Settings  ›  Ortak arayüz", std::move(rows));
		m->panel->accepted = {};
		m->panel->cancelled = [this]() { closePanel(); };
		m->panel->selected = [this, ci](int index)
		{
			if (ci->getState(index) > 0)
			{
				ci->startMMI(index);
				m->panel->setMessage("Modül menüsü bekleniyor…");
			}
		};
	}
	else if (ci->availableMMI(slot))
	{
		const auto screen = ci->getNativeScreen(slot);
		std::string title = ci->getAppName(slot), message;
		std::vector<Row> rows;
		if (screen.kind == NativeMMIScreen::Closed)
		{
			commonInterface();
			return;
		}
		for (const auto &text : screen.texts)
		{
			if (text.type == 0)
				title = text.value;
			else if (text.type <= 2)
				message += text.value + "\n";
			else
				rows.push_back(action(text.value, std::to_string(text.type - 2)));
		}
		if (screen.kind == NativeMMIScreen::Enquiry)
			rows = {entry(screen.prompt, "", "answer", screen.blind)};
		m->panel->setPage(title, std::move(rows), screen.kind == NativeMMIScreen::Enquiry ? "Gönder" : "");
		m->panel->setMessage(message);
		m->panel->cancelled = [this, ci, slot, screen]()
		{
			if (screen.kind == NativeMMIScreen::Enquiry)
				ci->cancelEnq(slot);
			else
				ci->stopMMI(slot);
			commonInterface();
		};
		if (screen.kind == NativeMMIScreen::Enquiry)
		{
			m->panel->selected = {};
			m->panel->accepted = [this, ci, slot, screen]()
			{
				auto answer = m->panel->rows()[0].value;
				if (screen.answerLength > 0 && answer.size() != static_cast<size_t>(screen.answerLength))
				{
					m->panel->setMessage("Yanıt uzunluğunu kontrol edin.");
					return;
				}
				ci->answerEnq(slot, answer.data());
			};
		}
		else
		{
			m->panel->accepted = {};
			m->panel->selected = [this, ci, slot](int index)
			{
				const auto rows = m->panel->rows();
				if (index >= 0 && static_cast<size_t>(index) < rows.size())
					ci->answerMenu(slot, std::stoi(rows[index].key));
			};
		}
	}
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::audioTracks()
{
	auto service = m->service();
	ePtr<iAudioTrackSelection> audio;
	if (!service || service->audioTracks(audio) || !audio)
		return;
	std::vector<Row> rows;
	for (int i = 0; i < audio->getNumberOfTracks(); ++i)
	{
		iAudioTrackInfo info;
		audio->getTrackInfo(info, i);
		auto row = action(info.getLanguage() + "  " + info.getDescription(), std::to_string(i));
		if (i == audio->getCurrentTrack())
			row.value = "Seçili";
		rows.push_back(row);
	}
	m->modal = true;
	m->panelKind = "audio-tracks";
	m->home->setActive(false);
	m->panel->setPage("Ses dili", std::move(rows));
	m->panel->accepted = {};
	m->panel->cancelled = [this]() { closePanel(); };
	m->panel->selected = [this, audio](int index)
	{
		// Some legacy services return the current track number when it is
		// selected again, rather than the normal zero success status.
		if (audio->getCurrentTrack() == index || !audio->selectTrack(index))
			closePanel();
		else
			m->panel->setMessage("Ses parçası seçilemedi.");
	};
	m->panel->show();
	refreshVideo();
}
void eMagicBoxApplication::subtitles()
{
	auto service = m->service();
	ePtr<iSubtitleOutput> output;
	if (!service || service->subtitle(output) || !output)
		return;
	std::vector<iSubtitleOutput::SubtitleTrack> tracks;
	output->getSubtitleList(tracks);
	std::vector<Row> rows{action("Kapalı", "off")};
	for (const auto &track : tracks)
		rows.push_back(action(track.language_code.empty() ? "Altyazı " + std::to_string(rows.size())
														  : track.language_code,
							  "track"));
	m->modal = true;
	m->panelKind = "subtitles";
	m->home->setActive(false);
	m->panel->setPage("Altyazı", std::move(rows));
	m->panel->accepted = {};
	m->panel->cancelled = [this]() { closePanel(); };
	m->panel->selected = [this, output, tracks](int index)
	{
		if (index == 0)
		{
			output->disableSubtitles();
			closePanel();
			return;
		}
		if (index < 1 || static_cast<size_t>(index) > tracks.size())
			return;
		output->disableSubtitles();
		auto widget = new eSubtitleWidget(child());
		widget->resize(size());
		widget->setZPosition(1);
		auto track = tracks[index - 1];
		if (output->enableSubtitles(widget, track))
		{
			delete widget;
			m->panel->setMessage("Altyazı açılamadı.");
		}
		else
		{
			widget->show();
			closePanel();
		}
	};
	m->panel->show();
	refreshVideo();
}

void eMagicBoxApplication::tkgsOptions()
{
	std::unique_ptr<json_object, decltype(&json_object_put)> options(
		json_tokener_parse(m->tkgs.getOptions().c_str()), json_object_put);
	auto value = [&](const char *key, const std::string &fallback)
	{
		json_object *field = nullptr;
		return options && json_object_object_get_ex(options.get(), key, &field)
				   ? std::string(json_object_get_string(field))
				   : fallback;
	};
	const std::vector<std::pair<std::string, std::string>> booleans = {{"Kapalı", "false"}, {"Açık", "true"}};
	std::vector<std::pair<std::string, std::string>> hours, minutes;
	for (int i = 0; i < 24; ++i)
		hours.emplace_back(std::to_string(i), std::to_string(i));
	for (int i = 0; i < 60; ++i)
		minutes.emplace_back(std::to_string(i), std::to_string(i));
	m->panelKind = "tkgs-options";
	m->panel->setPage(
		"Türksat TKGS  ›  Ayarlar",
		{choice("Liste düzeni", value("mode", "flexible"), "mode",
				{{"Esnek", "flexible"}, {"Otomatik", "auto"}}),
		 choice("Kanal sırası", value("order", "HD"), "order",
				{{"HD öncelikli", "HD"}, {"SD öncelikli", "SD"}}),
		 choice("Şifreli kanallar", value("encrypted", "false"), "encrypted", booleans),
		 choice("Otomatik kontrol", value("auto", "false"), "auto", booleans),
		 choice("Saat", value("hour", "4"), "hour", hours),
		 choice("Dakika", value("minute", "0"), "minute", minutes),
		 choice("Yalnız beklemede", value("standby_only", "true"), "standby_only", booleans),
		 choice("Okuma süresi", value("timeout", "60"), "timeout",
				{{"30 saniye", "30"}, {"60 saniye", "60"}, {"90 saniye", "90"}, {"120 saniye", "120"}}),
		 choice("Veri frekansı", value("beacon", "auto"), "beacon",
				{{"Otomatik", "auto"}, {"1", "0"}, {"2", "1"}, {"3", "2"}, {"4", "3"}})},
		"Kaydet");
	m->panel->selected = {};
	m->panel->cancelled = [this]() { tkgs(); };
	m->panel->accepted = [this]()
	{
		std::unique_ptr<json_object, decltype(&json_object_put)> options(json_object_new_object(),
																		 json_object_put);
		for (const auto &row : m->panel->rows())
		{
			json_object *value = nullptr;
			if (row.key == "auto" || row.key == "encrypted" || row.key == "standby_only")
				value = json_object_new_boolean(row.value == "true");
			else if (row.key == "hour" || row.key == "minute" || row.key == "timeout")
				value = json_object_new_int(std::stoi(row.value));
			else
				value = json_object_new_string(row.value.c_str());
			json_object_object_add(options.get(), row.key.c_str(), value);
		}
		m->tkgs.saveOptions(json_object_to_json_string_ext(options.get(), JSON_C_TO_STRING_PLAIN));
		tkgs();
	};
}
