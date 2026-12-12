/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <lib/gui/emagicbox.h>
#include <lib/gui/emagicboxframe.h>
#include <lib/gui/emagicboxdrawing.h>
#include <lib/magicbox/model.h>
#include <lib/magicbox/gamecatalog.h>
#include <lib/magicbox/recompilecatalog.h>
#include <lib/service/iservice.h>
#include <lib/base/message.h>
#include <lib/gdi/epng.h>
#include <lib/gdi/gfont.h>
#include <lib/gui/ewidgetdesktop.h>
#include <json-c/json.h>
#include <array>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <deque>
#include <fcntl.h>
#include <mutex>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace MagicBox;
using MagicBoxDrawing::Layout;
using MagicBoxDrawing::RadioTab;
namespace {
struct View {
	std::shared_ptr<Page> page;
	int index = 0;
	bool loaded = false;
	std::shared_ptr<Page> catalog = nullptr;
	int first = -1;
	int firstRow() const { return first >= 0 ? first : index / 8 * 8; }
};
using Clock = std::chrono::steady_clock;
constexpr int TVPreviewDelayMs = 2000;
constexpr int QuickPreviewDelayMs = 500;
constexpr int GamePreviewDelayMs = 150;
constexpr int FullscreenInfoMs = 3000;
constexpr int NumberTimeoutMs = 2000;
constexpr size_t MaxNumberDigits = 6;

bool radioStations(const std::string& key) {
	return key == "radio" || key.rfind("radio:province:", 0) == 0;
}

std::string rowNumber(unsigned value) {
	if (!value) return {};
	auto number = std::to_string(value);
	if (number.size() < 3) number.insert(0, 3 - number.size(), '0');
	return number;
}

void paintIcon(gPainter& painter, gPixmap* icon, const eRect& box) {
	const auto offset = ePoint((box.width() - icon->size().width()) / 2, (box.height() - icon->size().height()) / 2);
	painter.blit(icon, box.topLeft() + offset, eRect(), gPainter::BT_ALPHABLEND);
}

const char *rowLabel(const Row &row) {
	if (row.kind == "game-file") {
		if (row.group == MagicBoxRecompile::Category) return "C++";
		if (row.group == "amiga") return "AMIGA";
		if (row.group == "c64") return "C64";
		if (MagicBoxGames::snes(row.group)) return "SNES";
		if (MagicBoxGames::megaDrive(row.group)) return "MD";
		return MagicBoxGames::openbor(row.group) ? "PAK" : "FBA";
	}
	if (row.kind == "media-file") return "MEDYA";
	if (row.radio()) return "♪";
	if (!row.playable()) return "▸";
	return row.group == "tv" ? "TV" : row.group == "live" ? "LIVE" : "VOD";
}
}
struct eMagicBoxHome::State {
	Model model;
	eFixedMessagePump<int> pump{eApp, 1};
	ePtr<eTimer> previewTimer = eTimer::create(eApp);
	ePtr<eTimer> iconTimer = eTimer::create(eApp);
	ePtr<eTimer> infoTimer = eTimer::create(eApp);
	ePtr<eTimer> numberTimer = eTimer::create(eApp);
	ePtr<eSocketNotifier> metricsNotifier;
	int metricsFd = -1;
	std::map<std::string,ePtr<gPixmap>> icons;
	std::deque<std::string> iconOrder;
	int iconNext=0;
	eSize iconSize;
	ePtr<gPixmap> gamePreviewFrame;
	eRect gamePreviewFrameRect;
	ePtr<gFont> font, small, title, star;
	std::array<View, MagicBoxDrawing::tabs.size()> views;
	std::array<std::vector<View>, MagicBoxDrawing::tabs.size()> histories;
	std::mutex mutex;
	std::deque<std::shared_ptr<Page>> completed;
	std::map<std::string,bool> favoriteOverlay;
	std::map<std::string,unsigned> favoritePending;
	std::string waiting, message, numberInput;
	int tab = 0, backgroundWidth = 0;
	bool scartFonts = false;
	bool active = false, fullscreen = false, playbackReady = false;
	bool gamePreviewVisible = false;
	bool directPlay = false;
	bool infoVisible = false;
	std::string playbackMessage="Yayın bekleniyor. Anten ve tuner ayarlarını kontrol edin.";
	std::string radioStation;
	Clock::time_point input{};
	std::deque<double> latencies;
	unsigned paintCount = 0, backgroundLoads = 0, actionCount = 0, invalidations = 0;
	unsigned previewRequests = 0, previewCancels = 0;
	~State() { metricsNotifier=0;if(metricsFd>=0)::close(metricsFd);model.shutdown(); }
	View& view() { return views[tab]; }
	const Row* current() const { const auto& v = views[tab]; return v.page && v.index >= 0 && v.index < static_cast<int>(v.page->rows.size()) ? &v.page->rows[v.index] : nullptr; }
	void orderRadio() {
		auto& radio = views[RadioTab];
		if (!radio.catalog) return;
		const bool hasSelection = radio.page && radio.page->key == radio.catalog->key && radio.index < int(radio.page->rows.size());
		const auto selected = hasSelection ? radio.page->rows[radio.index].key : "";
		const bool wasShortcut = hasSelection && radio.page->isShortcut(radio.index);
		const int screenRow = radio.index - radio.firstRow();
		auto page = model.radioPage(*radio.catalog);
		const auto normal = page->rows.begin() + page->shortcutEnd();
		const auto matches = [&](const Row& station) { return station.key == selected; };
		const auto row = std::find_if(wasShortcut ? page->rows.begin() + page->shortcutStart : normal,
			wasShortcut ? normal : page->rows.end(), matches);
		const bool sameRow = hasSelection && row != (wasShortcut ? normal : page->rows.end());
		const auto fallback = sameRow ? row : std::find_if(normal, page->rows.end(), matches);
		radio.index = fallback == page->rows.end() ? 0 : int(fallback - page->rows.begin());
		const int first = std::max(0, radio.index - screenRow);
		radio.first = sameRow && first != radio.index / 8 * 8 ? first : -1;
		radio.page = std::move(page);
		radio.loaded = true;
	}
	std::string radioStatus() const {
		if (radioStation.empty()) return "OK ile dinle";
		return playbackReady ? "Çalıyor: " + radioStation : playbackMessage;
	}
	int previewDelayMs() const {
		if (tab == 6) return GamePreviewDelayMs;
		const auto row = current();
		return tab == 1 || (row && row->group == "live") ? QuickPreviewDelayMs : TVPreviewDelayMs;
	}
	void deliver(std::shared_ptr<Page> result) { { std::lock_guard<std::mutex> guard(mutex); completed.push_back(std::move(result)); } pump.send(1); }
	void cancelPreview(eMagicBoxHome* owner) { previewTimer->stop(); ++previewCancels; owner->requested(10); }
};
eMagicBoxHome::eMagicBoxHome(eWidget *parent): eWidget(parent), m(new State) {
	CONNECT(m->pump.recv_msg, eMagicBoxHome::receive);
	CONNECT(m->previewTimer->timeout, eMagicBoxHome::preview);
	CONNECT(m->iconTimer->timeout, eMagicBoxHome::loadIcon);
	m->numberTimer->timeout.connect([this]() {
		if (m->numberInput.size() < 3) clearDigits();
		else jumpToNumber();
	});
	m->infoTimer->timeout.connect([this]() {
		m->infoVisible = false;
		if (m->fullscreen) invalidate(Layout(size()).infoBar());
	});
	// Optional diagnostics are requested through a fixed /tmp file. No polling,
	// Python execution hook, network listener or persistent flash writes.
	m->metricsFd=inotify_init1(IN_NONBLOCK|IN_CLOEXEC);
	if(m->metricsFd>=0) {
		if(inotify_add_watch(m->metricsFd,"/tmp",IN_CLOSE_WRITE)<0) { ::close(m->metricsFd);m->metricsFd=-1; }
		else { m->metricsNotifier=eSocketNotifier::create(eApp,m->metricsFd,eSocketNotifier::Read);CONNECT(m->metricsNotifier->activated,eMagicBoxHome::reportMetrics); }
	}
	setTransparent(0);
	open("tv");
}
eMagicBoxHome::~eMagicBoxHome() {
	m->previewTimer->stop();
	m->iconTimer->stop();
	m->infoTimer->stop();
	m->numberTimer->stop();
	// Model joins before its completion pump can be destroyed.
	delete m;
}
void eMagicBoxHome::setActive(bool active) { m->active = active; if (!active) { clearDigits();m->input={};m->cancelPreview(this);m->iconTimer->stop(); } else if (!m->fullscreen) { m->previewTimer->start(m->previewDelayMs(), true);prepareIcons(); } }
void eMagicBoxHome::layoutChanged() { redraw(true); }
int eMagicBoxHome::handleAction(int action) { return event(evtAction, nullptr, reinterpret_cast<void*>(static_cast<intptr_t>(action))); }
int eMagicBoxHome::getTab() const { return m->tab; }
int eMagicBoxHome::getSelection() const { return m->views[m->tab].index; }
std::string eMagicBoxHome::getService() const { auto row = m->current(); return row ? m->model.service(*row) : ""; }
std::string eMagicBoxHome::getGameVideo() const {
	const auto row = m->current();
	return m->tab == 6 && row ? row->gameVideo : "";
}
std::string eMagicBoxHome::getGameSnap() const {
	const auto row = m->current();
	return m->tab == 6 && row ? row->gameSnap : "";
}
std::string eMagicBoxHome::getGroup() const {auto row=m->current();return row?row->group:"";}
std::string eMagicBoxHome::getRadioStationId() const {
	const auto row = m->current();
	return row && row->radio() && row->playable() ? row->id : "";
}
void eMagicBoxHome::recordRadioPlay(const std::string& stationId) {
	m->model.recordRadioPlay(stationId, [this](std::shared_ptr<Page> p) { m->deliver(std::move(p)); });
}
std::string eMagicBoxHome::getName() const { auto row = m->current(); return row ? row->name : "Magic Box"; }
std::string eMagicBoxHome::getFrontPanelName() const {
	const auto row = m->current();
	if (!row) return "";
	if (!row->province.empty()) {
		const auto separator = row->name.find(" - ");
		if (separator != std::string::npos)
			return row->name.substr(separator + 3) + " - " + row->name.substr(0, separator);
	}
	return row->name;
}
std::string eMagicBoxHome::getMessage() const { return m->message; }
void eMagicBoxHome::restoreServiceSelection(const std::string& reference) {
	auto& view = m->view();
	if (reference.empty() || !view.page) return;
	for (size_t index = 0; index < view.page->rows.size(); ++index) {
		const auto& row = view.page->rows[index];
		if (row.playable() && eServiceReference(m->model.service(row)).toCompareString() == reference) {
			const int previous = view.index, first = view.firstRow();
			view.index = int(index);
			if (view.index < first || view.index >= first + 8) view.first = -1;
			redraw(first != view.firstRow(), previous);
			return;
		}
	}
}
void eMagicBoxHome::reloadAccount() { m->views[1] = {}; m->views[3] = {}; m->views[5] = {}; m->histories[1].clear(); m->histories[3].clear(); if (m->tab == 1) open("iptv"); else if (m->tab == 5) open("nostalji"); }
void eMagicBoxHome::cancelAccount() { m->model.cancel(); }
void eMagicBoxHome::reloadTV() { m->model.invalidate("tv");m->views[0] = {}; if (m->tab == 0) open("tv",true); }
void eMagicBoxHome::saveAccount(const std::string& url, const std::string& user, const std::string& password) {
	m->message = "Hesap kontrol ediliyor…"; redraw();
	m->model.saveAccount({url, user, password, "ts"}, [this](std::shared_ptr<Page> p) { m->deliver(std::move(p)); });
}
void eMagicBoxHome::saveNostaljiAccount(const std::string& url, const std::string& user, const std::string& password) {
	m->message = "Hesap kontrol ediliyor…"; redraw();
	m->model.saveAccount({url, user, password, "ts"}, [this](std::shared_ptr<Page> p) { m->deliver(std::move(p)); }, true);
}
void eMagicBoxHome::setTab(int tab) {
	if (tab < 0 || tab >= static_cast<int>(m->views.size()) || tab == m->tab) return;
	clearDigits();
	m->model.cancel(); m->waiting.clear(); m->cancelPreview(this);
	if (m->fullscreen) { m->fullscreen = false; requested(5); }
	m->tab = tab; m->directPlay = tab == 5; m->message.clear();
	requested(14);
	if (!m->views[tab].loaded) {
		if (tab == 4) requested(2);
		else open(m->views[tab].page && !m->views[tab].page->key.empty() ? m->views[tab].page->key : tab == 0 ? "tv" : tab == 1 ? "iptv" : tab == 2 ? "media" : tab == 6 ? "games" : tab == 5 ? "nostalji" : tab == RadioTab ? "radio" : "favorites");
	}
	requested(8);redraw(true); if (m->active && tab != 4 && tab != 2) m->previewTimer->start(m->directPlay ? 0 : m->previewDelayMs(), true);
}
void eMagicBoxHome::setFullscreen(bool fullscreen) {
	clearDigits();
	m->fullscreen = fullscreen; m->previewTimer->stop(); m->infoTimer->stop();
	m->infoVisible = fullscreen;
	if (fullscreen && m->playbackReady) m->infoTimer->start(FullscreenInfoMs, true);
	redraw(true);
}
void eMagicBoxHome::setPlaybackState(bool available,const std::string& message) {
	if(m->playbackReady==available && m->playbackMessage==message)return;
	m->playbackReady=available;m->playbackMessage=message;
	if (m->fullscreen) {
		m->infoVisible = true; m->infoTimer->stop();
		if (available) m->infoTimer->start(FullscreenInfoMs, true);
	}
	if (!m->radioStation.empty()) redraw();
	else invalidate(m->fullscreen?gRegion::invalidRegion():gRegion(Layout(size()).preview()));
}
void eMagicBoxHome::setRadioStation(const std::string &name) {
	if (m->radioStation == name) return;
	m->radioStation = name;
	redraw();
}
void eMagicBoxHome::setGamePreviewVisible(bool visible) {
	if (m->gamePreviewVisible == visible) return;
	m->gamePreviewVisible = visible;
	if (m->gamePreviewFrame) return;
	invalidate(Layout(size()).preview());
}
bool eMagicBoxHome::gamePreviewVisible() const { return m->gamePreviewVisible; }
void eMagicBoxHome::setGamePreviewFrame(const ePtr<gPixmap> &frame, const eRect &rect) {
	if (!frame && !m->gamePreviewFrame) return;
	m->gamePreviewFrame = frame;
	m->gamePreviewFrameRect = rect;
	invalidate(Layout(size()).preview());
}
bool eMagicBoxHome::gamePreviewHeld() const { return bool(m->gamePreviewFrame); }
void eMagicBoxHome::showMessage(const std::string &message) { m->message = message; redraw(); }
void eMagicBoxHome::setSettings(const std::string& rows) {
	auto page = std::make_shared<Page>(); page->key = "settings"; page->title = "Settings";
	json_object* root = json_tokener_parse(rows.c_str());
	if (root && json_object_get_type(root) == json_type_array) {
		for (size_t i = 0; i < json_object_array_length(root); ++i) {
			auto entry = json_object_array_get_idx(root, i);
			if (entry && json_object_get_type(entry) == json_type_string) { Row r; r.name = json_object_get_string(entry); r.kind = "setting"; page->rows.push_back(std::move(r)); }
		}
	}
	if (root) json_object_put(root);
	m->model.numberSettings(page, [this](std::shared_ptr<Page> result) { m->deliver(std::move(result)); });
}
void eMagicBoxHome::open(const std::string& key, bool force) {
	clearDigits();
	m->cancelPreview(this); m->message.clear();
	if (key == "nostalji") m->directPlay = true;
	if (!force && !MagicBoxGames::liveLibrary(key)) if (auto page = m->model.cached(key)) {
		m->waiting.clear();
		if (radioStations(key)) { m->view().catalog = page; m->orderRadio(); }
		else m->view() = {page, 0, true};
		requested(8);redraw(true); m->previewTimer->start(m->directPlay ? 0 : m->previewDelayMs(), true); return;
	}
	m->waiting = key;
	if (!force) { auto loading = std::make_shared<Page>(); loading->title = key == "tv" ? "TV" : m->tab == RadioTab ? "Radyo" : key == "nostalji" ? "Nostalji TV" : key == "favorites" ? "Favorites" : key.rfind("media",0)==0 ? "Medya" : key.rfind("games",0)==0 ? "Games" : "IPTV"; loading->key = key; m->view() = {loading, 0}; }
	m->message = "Liste hazırlanıyor…"; requested(8);redraw(true);
	m->model.request(key, [this](std::shared_ptr<Page> page) { m->deliver(std::move(page)); }, force);
}
void eMagicBoxHome::receive(const int&) {
	std::deque<std::shared_ptr<Page>> queue;
	{ std::lock_guard<std::mutex> guard(m->mutex); queue.swap(m->completed); }
	for (auto& page : queue) {
		if (page->key == "settings") {
			auto& view = m->views[4];
			view = {page, std::min(view.index, std::max(0, int(page->rows.size()) - 1)), true};
			if (m->tab == 4) { m->message = page->error; requested(8); redraw(true); }
		} else if (page->key == "account-change" || page->key == "nostalji-account-change") {
			m->message = page->error;
			const bool nostalji = page->key == "nostalji-account-change";
			if (page->error.empty()) { requested(nostalji ? 12 : 6); } else requested(nostalji ? 13 : 7);
		} else if (page->key == "favorite-change") {
			m->message = page->error;
			if(!page->rows.empty()) {
				auto key=page->rows[0].key;auto pending=m->favoritePending.find(key);
				if(pending!=m->favoritePending.end() && --pending->second==0) { m->favoritePending.erase(pending);m->favoriteOverlay.erase(key); }
			}
			m->views[3] = {};
			const bool radio = !page->rows.empty() && page->rows.front().radio();
			if (radio) m->orderRadio();
			if (m->tab == 3) open("favorites");
			else {
				if (radio && m->tab == RadioTab) requested(8);
				redraw(radio && m->tab == RadioTab);
			}
		} else if (page->key == "radio-recent-change") {
			auto& radio = m->views[RadioTab];
			if (!page->error.empty()) {
				if (m->tab == RadioTab || m->tab == 3) showMessage(page->error);
			} else if (radio.page && radio.page->key == "radio:recent") {
				radio.loaded = false;
				if (m->tab == RadioTab && m->waiting.empty()) open("radio:recent", true);
			}
		} else if (page->key == m->waiting) {
			if (radioStations(page->key)) { m->view().catalog = page; m->orderRadio(); }
			else {
				int index = m->view().index;
				if (page->key == "radio:recent") {
					const auto selected = m->current();
					const auto row = std::find_if(page->rows.begin(), page->rows.end(), [&](const Row& station) {
						return selected && station.key == selected->key;
					});
					if (row != page->rows.end()) index = int(row - page->rows.begin());
				}
				m->view() = {page, std::min(index, std::max(0, static_cast<int>(page->rows.size()) - 1)), true};
			}
			m->waiting.clear(); m->message = page->error; requested(8);redraw(true);
			if (m->active) m->previewTimer->start(m->directPlay ? 0 : m->previewDelayMs(), true);
		}
	}
}
void eMagicBoxHome::preview() {
	auto row=m->current();
	if (!m->active || m->fullscreen || !row) return;
	if (m->tab == 6 && row->kind == "game-file") {
		++m->previewRequests;
		requested(17);
	} else if (m->tab != 4 && row->playable() && (row->group=="tv" || row->group=="live")) {
		const bool direct = m->tab == 5 && m->directPlay;
		m->directPlay = false; ++m->previewRequests; requested(direct ? 1 : 0);
	}
}
void eMagicBoxHome::navigate(int amount) {
	if (m->fullscreen && (amount == -8 || amount == 8)) {
		auto row = m->current();
		if (row && row->playable() && row->group == "live") {
			auto& view = m->view();
			const int count = view.page->rows.size();
			const int step = amount == 8 ? 1 : -1; // Right advances, left goes back in both modes.
			for (int offset = 1; offset < count; ++offset) {
				const int next = (view.index + step * offset + count) % count;
				const auto& candidate = view.page->rows[next];
				if (candidate.playable() && candidate.group == "live") {
					view.index = next;
					selected(); // Use OK's immediate playback, PIN and timeshift checks.
					redraw(true);
					return;
				}
			}
			return;
		}
	}
	if (m->fullscreen) { m->cancelPreview(this);m->fullscreen = false; requested(5);requested(8);redraw(true);m->previewTimer->start(m->previewDelayMs(),true); return; }
	auto& view = m->view(); if (!view.page || view.page->rows.empty()) return;
	const int old = view.index, count = view.page->rows.size();
	if (amount == -8 || amount == 8) {
		if (view.first >= 0) {
			const int first = std::max(0, view.first + amount);
			if (first < count) moveTo(std::min(first + old - view.first, count - 1), first);
			return;
		}
		const int page = std::max(0, std::min((count - 1) / 8, old / 8 + amount / 8));
		moveTo(std::min(page * 8 + old % 8, count - 1));
	} else moveTo((old + amount + count * 8) % count);
}
void eMagicBoxHome::moveTo(int position, int first) {
	auto& view = m->view();
	const auto row = m->current();
	const bool browsingGames = m->tab == 6 && row && row->kind == "game-file";
	if (!browsingGames) m->cancelPreview(this);
	const int old = view.index;
	const int oldFirst = view.firstRow();
	view.index = position;
	if (first >= 0) view.first = first;
	else if (position < oldFirst || position >= oldFirst + 8) view.first = -1;
	const bool pageChanged = oldFirst != view.firstRow();
	if (browsingGames && pageChanged) {
		redraw();
		prepareIcons();
	} else {
		redraw(pageChanged, old);
	}
	requested(8);
	if (!browsingGames)
		invalidate(Layout(size()).preview());
	m->previewTimer->start(m->previewDelayMs(), true);
}
void eMagicBoxHome::clearDigits() {
	m->numberTimer->stop();
	if (m->numberInput.empty()) return;
	m->numberInput.clear();
	redraw();
}
void eMagicBoxHome::enterDigit(unsigned digit) {
	const auto& page = m->view().page;
	if (!m->active || m->fullscreen || !page || page->rows.empty() || !m->waiting.empty() || digit > 9)
		return;
	m->previewTimer->stop();
	m->message.clear();
	m->numberInput += char('0' + digit);
	redraw();
	if (m->numberInput.size() == MaxNumberDigits) {
		jumpToNumber();
		return;
	}
	if (m->numberInput.size() >= 3) {
		const auto& input = m->numberInput;
		const unsigned prefix = std::stoul(input);
		const bool longer = input.front() != '0' && std::any_of(page->rows.begin(), page->rows.end(), [&](const Row& row) {
			for (unsigned number = row.number / 10; number >= prefix; number /= 10)
				if (number == prefix) return true;
			return false;
		});
		if (!longer) { jumpToNumber(); return; }
	}
	m->numberTimer->start(NumberTimeoutMs, true);
}
void eMagicBoxHome::jumpToNumber() {
	if (m->numberInput.empty()) return;
	const auto input = m->numberInput;
	clearDigits();
	const auto& page = m->view().page;
	if (!m->active || m->fullscreen || !page || !m->waiting.empty()) return;
	const unsigned number = std::stoul(input);
	const auto matches = [&](const Row& row) {
		return number && row.number == number;
	};
	const auto normal = page->rows.begin() + page->shortcutEnd();
	auto found = std::find_if(normal, page->rows.end(), matches);
	if (found == page->rows.end()) {
		found = std::find_if(page->rows.begin() + page->shortcutStart, normal, matches);
		if (found == normal) found = page->rows.end();
	}
	if (found == page->rows.end()) showMessage("Bu listede " + input + " numarası yok.");
	else moveTo(int(found - page->rows.begin()));
}
void eMagicBoxHome::selected() {
	auto row = m->current(); if (!row) return;
	m->previewTimer->stop();
	if (row->kind == "game-file") { requested(15); return; }
	if (!row->playable()) m->cancelPreview(this);
	if (row->kind == "media-file") { requested(9); return; }
	if (row->kind == "games-settings") { requested(16); return; }
	if (row->playable()) { requested(1); return; }
	if (row->kind == "login") { requested(3); return; }
	if (row->kind == "nostalji-login") { requested(11); return; }
	if (row->kind == "setting") { requested(4); return; }
	if (row->kind == "radio-unavailable") { showMessage(row->detail); return; }
	Row selected = *row; m->histories[m->tab].push_back(m->view());
	if (selected.kind == "radio-recent") open("radio:recent");
	else if (selected.kind == "radio-province") open("radio:province:" + selected.id);
	else if (selected.kind == "game-core") open("games:" + selected.group);
	else if (selected.kind == "media-folder") open("media:" + selected.reference);
	else if (selected.kind == "season") { auto page = std::make_shared<Page>(); page->title = selected.name; page->rows = selected.children; page->key = "season:" + selected.id; page->updateNumberWidth(); m->view() = {page, 0, true}; requested(8);redraw(true); }
	else if (selected.kind == "group") open("categories:" + selected.group);
	else if (selected.kind == "category") open("streams:" + selected.group + ":" + selected.id);
	else if (selected.kind == "series") open("series:series:" + selected.id);
}
void eMagicBoxHome::redraw(bool full, int previous) {
	++m->invalidations;
	if (full) { invalidate(); prepareIcons(); return; }
	const Layout layout(size());
	const auto row = [&](int index) {
		return layout.rowBounds(index, m->tab == RadioTab);
	};
	if (previous >= 0) {
		const int start = m->view().firstRow();
		invalidate(row(previous - start));
		invalidate(row(m->view().index - start));
	} else invalidate(row(0) | row(7));
	if (layout.scart) invalidate(m->tab == RadioTab ? layout.scartBox(36, 408, 696, 99) : layout.scartBox(36, 344, 696, 163));
	else {
		invalidate(layout.box(600, 568, 648, 85));
		invalidate(layout.box(38, 618, 533, 35));
	}
}
void eMagicBoxHome::prepareIcons() {
	m->iconTimer->stop();m->iconNext=0;
	const Layout layout(size());
	const auto iconSize = layout.icon(0, m->tab == RadioTab).size();
	if (m->iconSize != iconSize) {
		m->icons.clear(); m->iconOrder.clear(); m->iconSize = iconSize;
	}
	if(m->active && !m->fullscreen && m->tab!=4)m->iconTimer->start(0,true);
}
void eMagicBoxHome::loadIcon() {
	if(!m->active || m->fullscreen || !m->view().page || size().width()<=0)return;
	const Layout layout(size());
	const int start = m->view().firstRow();
	while(m->iconNext<8 && start+m->iconNext<static_cast<int>(m->view().page->rows.size())) {
		const int row = m->iconNext++;
		const auto& station = m->view().page->rows[start + row];
		const auto& name = station.picon;
		if(name.size()<5 || name.size()>80 || name.substr(name.size()-4)!=".png" || name.substr(0,name.size()-4).find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)continue;
		if(m->icons.count(name)) { m->iconOrder.erase(std::remove(m->iconOrder.begin(),m->iconOrder.end(),name),m->iconOrder.end());m->iconOrder.push_back(name);continue; }
		ePtr<gPixmap> image;
		const auto path = std::string("/usr/share/enigma2/magicbox/assets/") + (station.radio() ? "radio-logos/" : "picons/") + name;
		loadPNG(image, path.c_str(), 0, 0);
		const auto iconBox = layout.icon(row, m->tab == RadioTab);
		if(image) {
			eSize target = iconBox.size();
			if (station.radio()) {
				const double pixelAspect = layout.scart ? (4.0 * size().height()) / (3.0 * size().width()) : 1.0;
				const double width = image->size().width() / pixelAspect;
				const double height = image->size().height();
				const double scale = std::min(target.width() / width, target.height() / height);
				target = eSize(std::max(1, int(width * scale)), std::max(1, int(height * scale)));
			}
			if(image->size()!=target) {
				ePtr<gPixmap> scaled=MagicBoxDrawing::smoothPixmap(image,target);
				image=scaled;
			}
			if(image) getDesktop(0)->makeCompatiblePixmap(*image);
		}
		m->icons[name]=image;m->iconOrder.push_back(name);
		while(m->iconOrder.size()>32) { m->icons.erase(m->iconOrder.front());m->iconOrder.pop_front(); }
		invalidate(iconBox);
		m->iconTimer->start(0,true);return;
	}
}
void eMagicBoxHome::paint(gPainter& p, const gRegion& region) {
	++m->paintCount;
	int w = size().width(), h = size().height(); if (!w || !h) return;
	const Layout layout(size());
	auto rect = [&](int x, int y, int a, int b) { return layout.box(x, y, a, b); };
	if (!m->font || m->backgroundWidth != w || m->scartFonts != layout.scart) {
		m->font = layout.scart ? layout.scartFont(18) : layout.font(23);
		m->small = layout.scart ? layout.scartFont(16) : layout.font(18);
		m->title = layout.scart ? layout.scartFont(22) : layout.font(29);
		m->star = layout.scart ? layout.scartFont(19) : layout.font(27, true);
		m->scartFonts = layout.scart;
		m->backgroundWidth = w; ++m->backgroundLoads;
	}
	if (layout.scart) {
		paintScart(p, region);
		finishPaint();
		return;
	}
	auto fill = [&](int x, int y, int a, int b, unsigned color) { auto box=rect(x,y,a,b);if((region&box).empty())return;p.setForegroundColor(gRGB(color));p.fill(box); };
	auto text = [&](int x, int y, int a, int b, const std::string& value, unsigned color,
			int font = 0, int align = gPainter::RT_HALIGN_LEFT) {
		if ((region & rect(x, y, a, b)).empty()) return;
		p.setForegroundColor(gRGB(color)); p.setFont(font == 1 ? m->small : font == 2 ? m->title : font == 3 ? m->star : m->font);
		// Ellipsis reserves another glyph and can cut a single UTF-8 symbol
		// midway through its bytes. Fixed-size icons must render intact.
		p.renderText(rect(x, y, a, b), value, align | gPainter::RT_VALIGN_CENTER | (font == 3 ? 0 : gPainter::RT_ELLIPSIS) | gPainter::RT_BLEND);
	};
	p.clip(region);
	if (m->fullscreen) {
		// Keep the decoder plane visible while the next stream connects.
		p.setForegroundColor(gRGB(0xff000000));
		p.fill(eRect(ePoint(0, 0), size()));
		if (m->infoVisible) {
			fill(38, 604, 1204, 2, 0x36dfff);
			fill(38, 606, 1204, 88, 0x20102645);
			fill(38, 606, 5, 88, 0xffdc41);
			auto row = m->current();
			if (row) text(53, 614, 100, 39, rowNumber(row->number), 0xffdc41, 2, gPainter::RT_HALIGN_CENTER);
			text(159, 611, 1057, 44, getName(), 0xedf6ff, 2);
			const std::string source = row && row->group == "tv" ? "TV" : row && row->group == "media" ? "Medya" : m->tab == 5 ? "Nostalji TV" : "IPTV";
			text(56, 655, 70, 26, source, 0x8fc9e7, 1, gPainter::RT_HALIGN_CENTER);
			text(159, 655, 1057, 27, m->playbackReady ? (row ? row->detail : "") : m->playbackMessage, 0xabc9dc, 1);
		}
		p.clippop();finishPaint();return;
	}
	if (auto *background = magicBoxBackground(w)) p.blit(background, ePoint(0, 0));
	else {
		p.setForegroundColor(gRGB(0x000718));
		p.fill(eRect(ePoint(0, 0), size()));
	}
	fill(30, 125, 1220, 46, 0x06132f);
	for (const auto& tab : MagicBoxDrawing::tabs) {
		if (tab.id == m->tab) MagicBoxDrawing::selectedTab(p, tab, layout);
		text(tab.x, 126, tab.width, 44, tab.label, tab.id == m->tab ? 0xedf6ff : 0xabc9dc, 0, gPainter::RT_HALIGN_CENTER);
	}
	text(1010, 50, 230, 36, "MAGIC BOX OS", 0x3ee8ff, 1, gPainter::RT_HALIGN_CENTER);
	const auto& view = m->view(); auto page = view.page;
	const bool radioList = m->tab == RadioTab;
	const bool cities = radioList && page && page->key == "radio:provinces";
	const int numberExtra = page ? 14 * int(page->numberDigits - 3) : 0;
	const int start = view.firstRow();
	for (int i = 0; i < 8; ++i) {
		int y = 194 + i * 52; bool selected = start + i == view.index;
		fill(39, y, 531, 50, selected ? 0x36dfff : 0x17375a); fill(41, y + 2, 527, 46, selected ? 0x103e69 : 0x07142f);
		if (!page || start + i >= static_cast<int>(page->rows.size())) continue;
		const auto& row = page->rows[start + i];
		const bool shortcut = page->isShortcut(start + i);
		if (shortcut && !selected) fill(41, y + 2, 527, 46, 0x142540);
		if (i && start + i == int(page->shortcutEnd()))
			fill(39, y, 531, 2, 0x344d63);
		fill(39, y, 5, 50, selected ? 0xffdc41 : 0x17375a);
		if (!radioList) {
			fill(50, y + 6, 66, 38, 0x132a46);
			text(50, y + 5, 66, 40, rowLabel(row), 0x8fc9e7,
				!row.radio() && (row.playable() || row.kind=="media-file" || row.kind=="game-file") ? 1 : 3, gPainter::RT_HALIGN_CENTER);
		}
		const auto icon = m->icons.find(row.picon);
		const auto iconBox = layout.icon(i, radioList);
		if (!(region & iconBox).empty() && icon != m->icons.end() && icon->second)
			paintIcon(p, icon->second, iconBox);
		else if (radioList && row.radio()) text(52, y + 3, 43, 44, "♪", 0x8fc9e7, 3, gPainter::RT_HALIGN_CENTER);
		else if (row.kind == "radio-recent") text(52, y + 3, 43, 44, "▸", 0x8fc9e7, 3, gPainter::RT_HALIGN_CENTER);
		text(radioList ? 102 : 124, y + 3, 51 + numberExtra, 44, rowNumber(row.number),
			selected ? 0xffdc41 : 0xa1bfd3, 0, gPainter::RT_HALIGN_RIGHT);
		text((radioList ? 163 : 184) + numberExtra, y + 3, (radioList ? 344 : 340) - numberExtra, 44, row.name, row.kind == "radio-unavailable" ? 0xa1bfd3 : 0xedf6ff);
		bool favorite=m->favoriteOverlay.count(row.key)?m->favoriteOverlay.at(row.key):m->model.favorite(row);
		if (favorite) text(radioList ? 507 : 528, y + 3, radioList ? 52 : 31, 44, "★", 0xffdc41, 3, gPainter::RT_HALIGN_CENTER);
	}
	fill(600, 190, 646, 368, 0x36dfff);
	fill(603, 193, 640, 362, 0xff000000);
	auto row = m->current();
	const bool game = row && row->kind == "game-file";
	const bool radio = row && row->radio();
	const bool showVideo = row && (game ? m->gamePreviewVisible : !radio && m->radioStation.empty() && row->playable() && m->playbackReady);
	if (game && m->gamePreviewFrame) {
		fill(603, 193, 640, 362, 0x00000000);
		if (!(region & m->gamePreviewFrameRect).empty())
			p.blitScale(m->gamePreviewFrame, m->gamePreviewFrameRect);
	} else if (game && !showVideo) {
		fill(603, 193, 640, 362, 0x00000000);
	} else if (!game && !showVideo) {
		fill(603, 193, 640, 362, 0x050d22);
		text(628, 290, 590, 60, row && (row->playable() || row->group=="media")?row->name:page ? page->title : "Magic Box", 0xedf6ff, 2, gPainter::RT_HALIGN_CENTER);
		if (!row || !row->playable()) text(628, 356, 590, 68, m->message.empty() ? row && row->kind=="media-file" ? "OK ile oynat" : "OK ile aç" : m->message, 0xabc9dc, 1, gPainter::RT_HALIGN_CENTER);
	}
	if (!game)
		text(608, 568, 638, 43, row ? row->name : page ? page->title : "Magic Box", 0xedf6ff, 2);
	text(609, game ? 568 : 613, 635, 29, m->message.empty() ? (radio && row->playable() ? m->radioStatus() : row && !game ? row->detail : "") : m->message, 0xa8cde5, 1);
	if (game && MagicBoxGames::computer(row->group))
		text(609, 613, 635, 29, "İlk ekranı kaydet: oyunda Duraklat → Sarı", 0xffdc41, 1);
	fill(40, 618, 260, 32, 0x081d3c);
	text(40, 618, 260, 32, m->numberInput.empty() ? (page ? std::to_string(page->rows.size() - page->shortcutEnd()) + " öğe" : "") : "Numara " + m->numberInput, 0xedf6ff, 1, gPainter::RT_HALIGN_CENTER);
	fill(0, 663, 1280, 2, 0x32dcff); fill(0, 665, 1280, 55, 0x06162e);
	text(38, 677, 200, 31, radioList ? row && row->radio() ? "OK  Dinle" : "OK  Aç" : "OK  Aç / Tam ekran", 0xedf6ff, 1);
	text(268, 677, 140, 31, "●  Geri", 0xe33852, 1);
	text(430, 677, 210, 31, "●  Yenile", 0x38d978, 1);
	if (m->tab != 2 && m->tab != 6 && !cities) text(650, 677, 119, 31, "★  Favori", 0xffdc41, 1);
	if (radioList && page && page->key == "radio") text(779, 677, 106, 31, "●  İller", 0x60baff, 1);
	text(900, 677, 340, 31, "◀ ▶ Sayfa    ‹ › Sekme", 0xabc9dc, 1);
	p.clippop();
	finishPaint();
}
void eMagicBoxHome::paintScart(gPainter &p, const gRegion &region) {
	const Layout layout(size());
	auto fill = [&](const eRect &box, unsigned color) {
		if ((region & box).empty()) return;
		p.setForegroundColor(gRGB(color));
		p.fill(box);
	};
	auto text = [&](int x, int y, int width, int height, const std::string &value,
			unsigned color, gFont *font, int align = gPainter::RT_HALIGN_LEFT) {
		const auto box = layout.scartBox(x, y, width, height);
		if (value.empty() || (region & box).empty()) return;
		p.setForegroundColor(gRGB(color));
		p.setFont(font);
		p.renderText(box, value, align | gPainter::RT_VALIGN_CENTER | gPainter::RT_ELLIPSIS | gPainter::RT_BLEND);
	};
	constexpr unsigned white = 0xf1f5fa, muted = 0xbdccda, accent = 0xffd356;
	p.clip(region);
	const auto row = m->current();
	const auto &view = m->view();
	const auto page = view.page;
	const eRect screen(ePoint(0, 0), size());
	if (m->fullscreen) {
		fill(screen, 0xff000000);
		if (m->infoVisible) {
			fill(layout.infoBar(), 0x142437);
			fill(layout.scartBox(36, 460, 696, 3), accent);
			if (row) text(50, 471, 94, 32, rowNumber(row->number), accent, m->title);
			text(150, 471, 566, 32, getName(), white, m->title);
			text(150, 508, 566, 27, m->playbackReady ? (row ? row->detail : "") : m->playbackMessage, muted, m->small);
		}
		p.clippop();
		return;
	}

	fill(screen, 0x090f18);
	if (!(region & layout.scartBox(36, 23, 696, 74)).empty())
		MagicBoxDrawing::scartHeader(p, layout, m->tab);
	const bool radioList = m->tab == RadioTab;
	const bool cities = radioList && page && page->key == "radio:provinces";
	const int numberExtra = page ? 12 * int(page->numberDigits - 3) : 0;
	const int start = view.firstRow();
	for (int i = 0; page && i < 8 && start + i < int(page->rows.size()); ++i) {
		const int y = layout.scartRowY(i, radioList), height = layout.scartRowHeight(radioList);
		const auto bounds = layout.rowBounds(i, radioList);
		if ((region & bounds).empty()) continue;
		const bool selected = start + i == view.index;
		const auto &item = page->rows[start + i];
		const bool shortcut = page->isShortcut(start + i);
		fill(bounds, selected ? 0x264c70 : shortcut ? 0x1b2b42 : 0x142131);
		if (i && start + i == int(page->shortcutEnd()))
			fill(layout.scartBox(36, y, 696, 2), 0x344d63);
		if (selected) fill(layout.scartBox(36, y, 4, height), accent);
		const auto icon = m->icons.find(item.picon);
		const auto iconBox = layout.icon(i, radioList);
		if (!(region & iconBox).empty() && icon != m->icons.end() && icon->second)
			paintIcon(p, icon->second, iconBox);
		else if (!radioList) text(44, y, 60, height, rowLabel(item), muted, m->small, gPainter::RT_HALIGN_CENTER);
		else if (item.radio()) text(49, y, 34, height, "♪", muted, m->small, gPainter::RT_HALIGN_CENTER);
		else if (item.kind == "radio-recent") text(49, y, 34, height, "▸", muted, m->small, gPainter::RT_HALIGN_CENTER);
		text(radioList ? 85 : 109, y, 51 + numberExtra, height, rowNumber(item.number), selected ? accent : muted,
			m->small, gPainter::RT_HALIGN_RIGHT);
		text((radioList ? 148 : 168) + numberExtra, y, (radioList ? 528 : 522) - numberExtra, height, item.name, item.kind == "radio-unavailable" ? muted : white, m->font);
		const auto favorite = m->favoriteOverlay.find(item.key);
		if (favorite != m->favoriteOverlay.end() ? favorite->second : m->model.favorite(item))
			text(radioList ? 680 : 697, y, radioList ? 44 : 27, height, "★", accent,
				radioList ? m->small : m->star, gPainter::RT_HALIGN_CENTER);
	}

	fill(layout.scartBox(36, radioList ? 408 : 353, 696, 2), 0x344d63);
	const bool game = row && row->kind == "game-file";
	const bool radio = row && row->radio();
	const bool showPreview = row && (game || (!radio && row->playable()));
	const int detailsWidth = showPreview ? 463 : 696;
	text(36, radioList ? 416 : 370, detailsWidth, 31, row ? row->name : page ? page->title : "", white, m->title);
	text(36, radioList ? 450 : 406, detailsWidth, 25, m->message.empty() ? (radio && row->playable() ? m->radioStatus() : row ? row->detail : "") : m->message, muted, m->small);
	if (game && MagicBoxGames::computer(row->group))
		text(36, 434, detailsWidth, 26, "İlk ekranı kaydet: Duraklat → Sarı", accent, m->small);
	if (page && !page->rows.empty())
		text(36, 478, detailsWidth, 25, m->numberInput.empty() ? std::to_string(page->rows.size() - page->shortcutEnd()) + " öğe" : "Numara " + m->numberInput, muted, m->small);
	if (showPreview) {
		fill(layout.scartBox(514, 366, 218, 140), 0x344d63);
		const bool decoder = game ? m->gamePreviewVisible : m->radioStation.empty() && m->playbackReady;
		fill(layout.preview(), decoder ? 0xff000000 : 0x0d1826);
		if (game && m->gamePreviewFrame && !(region & m->gamePreviewFrameRect).empty())
			p.blitScale(m->gamePreviewFrame, m->gamePreviewFrameRect);
	}

	fill(layout.scartBox(36, 514, 696, 2), 0x344d63);
	text(36, 521, 108, 27, radioList && row && row->radio() ? "OK  Dinle" : "OK  Aç", white, m->small);
	text(radioList ? 133 : 149, 521, 89, 27, "● Geri", 0xff8d96, m->small);
	text(radioList ? 222 : 250, 521, 113, 27, "● Yenile", 0x84efb1, m->small);
	if (m->tab != 2 && m->tab != 6 && !cities) text(radioList ? 335 : 372, 521, 102, 27, "★ Favori", accent, m->small);
	if (radioList && page && page->key == "radio") text(438, 521, 86, 27, "● İller", 0x60baff, m->small);
	text(radioList ? 526 : 493, 521, radioList ? 206 : 239, 27, "◀ ▶ Sayfa    ‹ › Sekme", muted, m->small, gPainter::RT_HALIGN_RIGHT);
	p.clippop();
}
void eMagicBoxHome::finishPaint() {
	if (m->input != Clock::time_point{}) {
		double elapsed = std::chrono::duration<double, std::milli>(Clock::now() - m->input).count();
		m->latencies.push_back(elapsed); if (m->latencies.size() > 256) m->latencies.pop_front(); m->input = {};
	}
}
std::string eMagicBoxHome::getMetrics() const {
	json_object* root = json_object_new_object();
	json_object_object_add(root, "display_layout", json_object_new_string(MagicBoxDrawing::scartLayout() ? "scart" : "hdmi"));
	json_object_object_add(root, "paint_count", json_object_new_int64(m->paintCount));
	json_object_object_add(root, "background_loads", json_object_new_int64(m->backgroundLoads));
	json_object_object_add(root, "action_count", json_object_new_int64(m->actionCount));
	json_object_object_add(root, "preview_delay_ms", json_object_new_int(m->previewDelayMs()));
	json_object_object_add(root, "preview_requests", json_object_new_int64(m->previewRequests));
	json_object_object_add(root, "preview_cancels", json_object_new_int64(m->previewCancels));
	json_object_object_add(root, "tab", json_object_new_int(m->tab));
	json_object_object_add(root, "selection", json_object_new_int(m->view().index));
	json_object_object_add(root, "visible_start", json_object_new_int(m->view().firstRow()));
	auto current=m->current();
	json_object_object_add(root,"page",json_object_new_string(m->view().page ? m->view().page->key.c_str() : ""));
	json_object_object_add(root,"rows",json_object_new_int(m->view().page?m->view().page->rows.size():0));
	const auto shortcuts = m->view().page ? m->view().page->shortcutCount : 0;
	json_object_object_add(root,"favorite_shortcuts",json_object_new_int(shortcuts));
	json_object_object_add(root,"selected_shortcut",json_object_new_boolean(current && m->view().page->isShortcut(m->view().index)));
	json_object_object_add(root,"selected_kind",json_object_new_string(current?current->kind.c_str():""));
	json_object_object_add(root,"selected_number",json_object_new_int(current?current->number:0));
	json_object_object_add(root,"selected_group",json_object_new_string(current?current->group.c_str():""));
	json_object_object_add(root,"selected_extension",json_object_new_string(current?current->extension.c_str():""));
	const bool favorite=current&&!current->key.empty()&&(m->favoriteOverlay.count(current->key)?m->favoriteOverlay.at(current->key):m->model.favorite(*current));
	json_object_object_add(root,"selected_favorite",json_object_new_boolean(favorite));
	json_object_object_add(root, "fullscreen", json_object_new_boolean(m->fullscreen));
	json_object_object_add(root, "playback_ready", json_object_new_boolean(m->playbackReady));
	json_object_object_add(root, "game_preview_visible", json_object_new_boolean(m->gamePreviewVisible));
	json_object_object_add(root, "game_preview_held", json_object_new_boolean(gamePreviewHeld()));
	json_object_object_add(root, "fullscreen_info_visible", json_object_new_boolean(m->fullscreen && m->infoVisible));
	json_object_object_add(root, "fullscreen_info_timeout_ms", json_object_new_int(FullscreenInfoMs));
	json_object_object_add(root, "loading", json_object_new_boolean(!m->waiting.empty()));
	auto values = json_object_new_array(); for (auto value : m->latencies) json_object_array_add(values, json_object_new_double(value));
	json_object_object_add(root, "input_to_paint_ms", values);
	std::string result = json_object_to_json_string_ext(root, JSON_C_TO_STRING_PLAIN); json_object_put(root); return result;
}
void eMagicBoxHome::reportMetrics(int) {
	alignas(inotify_event) char events[4096];bool requested=false;
	ssize_t count=::read(m->metricsFd,events,sizeof(events));
	if(count<=0)return;
	for(size_t at=0;at+sizeof(inotify_event)<=static_cast<size_t>(count);) {
		auto event=reinterpret_cast<const inotify_event*>(events+at);
		if(event->len>static_cast<size_t>(count)-at-sizeof(inotify_event))break;
		if((event->mask&IN_CLOSE_WRITE) && event->len && !std::strcmp(event->name,"magicbox-native-metrics.request"))requested=true;
		at+=sizeof(inotify_event)+event->len;
	}
	if(!requested)return;
	int input=::open("/tmp/magicbox-native-metrics.request",O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
	if(input<0)return;
	struct stat status{};char request[33]{};
	bool valid=fstat(input,&status)==0 && S_ISREG(status.st_mode) && status.st_size==32 && ::read(input,request,32)==32;
	::close(input);
	if(!valid || !std::all_of(request,request+32,[](char value) { return (value>='0'&&value<='9') || (value>='a'&&value<='f'); }))return;
	auto report=json_tokener_parse(getMetrics().c_str());if(!report)return;
	json_object_object_add(report,"request_id",json_object_new_string(request));
	json_object_object_add(report,"scope",json_object_new_string("Home input dispatch to paint command submission; excludes transport and framebuffer presentation"));
	std::string data=json_object_to_json_string_ext(report,JSON_C_TO_STRING_PLAIN);data+='\n';json_object_put(report);
	char temporary[]="/tmp/magicbox-native-metrics.XXXXXX";
	int output=mkostemp(temporary,O_CLOEXEC);if(output<0)return;
	size_t written=0;
	while(written<data.size()) { ssize_t amount=::write(output,data.data()+written,data.size()-written);if(amount<0 && errno==EINTR)continue;if(amount<=0)break;written+=amount; }
	bool complete=::close(output)==0 && written==data.size();
	if(!complete || ::rename(temporary,"/tmp/magicbox-native-metrics.json")<0)::unlink(temporary);
	::unlink("/tmp/magicbox-native-metrics.request");
}
int eMagicBoxHome::event(int ev, void* data, void* data2) {
	if (ev == evtPaint) { paint(*static_cast<gPainter*>(data2), *static_cast<gRegion*>(data)); return 0; }
	if (ev == evtAction) {
		// eWidget's default is -1, which eActionMap treats as handled.
		// A hidden/inactive home must let modal dialogs receive their keys.
		if (!m->active || !isVisible() || isLowered()) return 0;
		// A press already handled by home must not trigger a legacy InfoBar
		// action on release/long/repeat (e.g. yellow opening AudioSelection).
		if (reinterpret_cast<long>(data) == 1) return 1;
		const auto action = reinterpret_cast<long>(data2);
		if (!m->numberInput.empty()) {
			if (action == select) { jumpToNumber(); return 1; }
			clearDigits();
			if (action == back) return 1;
		}
		++m->actionCount;
		const auto invalidationsBefore=m->invalidations;
		const bool paintAlreadyPending=m->input!=Clock::time_point{};
		if(m->input==Clock::time_point{})m->input = Clock::now();
		switch (action) {
		case moveUp: navigate(-1); break;
		case moveDown: navigate(1); break;
		case pageUp: navigate(-8); break;
		case pageDown: navigate(8); break;
		case previousTab: setTab(MagicBoxDrawing::adjacentTab(m->tab, -1)); break;
		case nextTab: setTab(MagicBoxDrawing::adjacentTab(m->tab, 1)); break;
		case settings: if (m->tab != 4) setTab(4); else requested(2); break;
		case select: selected(); break;
		case back:
			if (m->fullscreen) { m->cancelPreview(this);m->fullscreen = false; requested(5);requested(8);redraw(true);m->previewTimer->start(m->previewDelayMs(),true); }
			else if (!m->histories[m->tab].empty()) {
				auto& history = m->histories[m->tab];
				m->model.cancel(); m->waiting.clear(); m->cancelPreview(this);
				m->view() = history.back(); history.pop_back();
				if (m->tab == RadioTab) m->orderRadio();
				requested(8); redraw(true); m->previewTimer->start(m->previewDelayMs(), true);
			}
			else if (m->tab) setTab(0);
			break;
		case favorite:
			if (auto row = m->current()) if (row->canFavorite()) {
				bool current=m->favoriteOverlay.count(row->key)?m->favoriteOverlay.at(row->key):m->model.favorite(*row);
				m->favoriteOverlay[row->key]=!current;++m->favoritePending[row->key];redraw(false, m->view().index);
				m->model.toggle(*row, [this](std::shared_ptr<Page> p) { m->deliver(std::move(p)); });
			}
			break;
		case radioProvinces:
			if (m->tab == RadioTab && m->view().loaded && m->view().page->key == "radio") {
				m->histories[m->tab].push_back(m->view());
				open("radio:provinces");
			}
			break;
		case refresh:
			if (m->view().page && m->tab != 4) {
				if(m->view().page->key.rfind("season:",0)==0 && !m->histories[m->tab].empty()) {
					auto parent=m->histories[m->tab].back();m->histories[m->tab].pop_back();
					open(parent.page->key,true);
				} else open(m->view().page->key, true);
			}
			break;
		default: return 0;
		}
		// A no-op key must not become a multi-second sample at the next repaint.
		// Modal screens are excluded when execEnd calls setActive(false).
		if(!paintAlreadyPending && m->invalidations==invalidationsBefore)m->input={};
		return 1;
	}
	return eWidget::event(ev, data, data2);
}
