/* Magic Box native home model. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_MODEL_H
#define ENIGMA_MAGICBOX_MODEL_H

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace MagicBox {

struct Row {
	std::string name, id, kind, group, reference, extension, key, scope, picon, detail;
	std::string province;
	std::string gameVideo;
	std::string gameSnap;
	std::vector<Row> children;
	unsigned number = 0;
	bool playable() const { return kind == "stream"; }
	bool radio() const { return group == "radio"; }
	bool canFavorite() const { return !key.empty() && (playable() || radio()); }
};
struct Page {
	std::string title, key, error;
	std::vector<Row> rows;
	bool stale = false;
	unsigned numberDigits = 3;
	size_t shortcutStart = 0;
	size_t shortcutCount = 0;
	size_t shortcutEnd() const { return shortcutStart + shortcutCount; }
	bool isShortcut(size_t index) const { return index >= shortcutStart && index < shortcutEnd(); }
	void updateNumberWidth();
};
struct Account {
	std::string url, username, password, output = "ts";
	bool valid() const { return !url.empty() && !username.empty() && !password.empty(); }
	std::string scope() const;
};
struct Paths {
	std::string data = "/usr/share/enigma2/magicbox";
	std::string gamesConfig = "/etc/enigma2/magicbox-games/paths.json";
	std::string account = "/etc/enigma2/magicbox-iptv/account.json";
	std::string nostaljiAccount = "/etc/enigma2/magicbox-nostalji/account.json";
	std::string favorites = "/etc/enigma2/magicbox-favorites/favorites.json";
	std::string radioHistory = "/etc/enigma2/magicbox-radio/recent.json";
	std::string cache = "/tmp/magicbox-iptv-cache-native";
	std::string channels = "/etc/enigma2/magicbox-tkgs/channels.json";
	std::string media = "/media/hdd/movie";
	std::string mediaMounts = "/media";
	std::string settings = "/etc/enigma2/settings";
	std::string numbers = "/etc/enigma2/magicbox-list-ids/numbers";
};

// One worker owns network, JSON parsing and durable writes. No Python/GIL here.
// Completion is delivered to Enigma2 through the widget's eFixedMessagePump.
class Model {
public:
	using Callback = std::function<void(std::shared_ptr<Page>)>;
	explicit Model(Paths paths = {});
	~Model();
	void shutdown();
	Model(const Model&) = delete;
	Model& operator=(const Model&) = delete;
	void request(const std::string& key, const Callback& callback, bool force = false);
	void numberSettings(std::shared_ptr<Page> page, const Callback& callback);
	std::shared_ptr<Page> cached(const std::string& key);
	void invalidate(const std::string& key);
	bool favorite(const Row& row) const;
	std::shared_ptr<Page> radioPage(const Page& catalog) const;
	void recordRadioPlay(const std::string& stationId, const Callback& callback);
	void toggle(const Row& row, const Callback& callback);
	bool hasAccount() const;
	void saveAccount(const Account& account, const Callback& callback, bool nostalji = false);
	std::string service(const Row& row) const;
	void cancel();
	static std::string digest(const std::string& value);
	static std::string quote(const std::string& value);
	static Account normalize(Account account);
private:
	Paths m_paths;
	mutable std::mutex m_mutex;
	std::condition_variable m_wake;
	std::deque<std::function<void()>> m_tasks;
	std::map<std::string, std::shared_ptr<Page>> m_cache;
	std::deque<std::string> m_lru;
	std::vector<Row> m_favorites;
	std::unordered_set<std::string> m_favoriteKeys;
	std::vector<std::string> m_radioHistory;
	std::unordered_map<std::string, unsigned> m_numbers;
	Account m_account, m_nostaljiAccount;
	bool m_corruptFavorites = false;
	std::atomic<bool> m_stop{false};
	std::atomic<unsigned> m_generation{0};
	std::thread m_worker;
	void run();
	void enqueue(std::function<void()> task);
	std::shared_ptr<Page> load(const std::string& key, bool force, unsigned generation);
	std::string fetch(const std::string& query, unsigned generation, const Account& account);
	void remember(const std::string& key, const std::shared_ptr<Page>& page);
	void numberPage(Page& page);
	void loadPrivate();
	std::shared_ptr<Page> favoritesPage() const;
};

} // namespace MagicBox
#endif
