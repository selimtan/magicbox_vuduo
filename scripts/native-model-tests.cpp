#include "model.h"
#include "../enigma2/lib/gui/emagicboxdrawing.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <curl/curl.h>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <set>
#include <sys/stat.h>
#include <zlib.h>

using namespace MagicBox;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using Result = std::shared_ptr<Page>;

template<typename F> Result wait(F action) {
	std::promise<Result> promise; auto future = promise.get_future();
	action([&](Result p) { promise.set_value(p); });
	if (future.wait_for(std::chrono::seconds(20)) != std::future_status::ready) throw std::runtime_error("Native worker timed out");
	return future.get();
}
std::string contents(const fs::path& path) { std::ifstream f(path); return {std::istreambuf_iterator<char>(f), {}}; }
std::string cacheContents(const fs::path& path) { auto file=gzopen(path.c_str(),"rb");assert(file);std::string text;char buffer[4096];int n;while((n=gzread(file,buffer,sizeof(buffer)))>0)text.append(buffer,n);assert(n==0 && gzclose(file)==Z_OK);return text; }
void playableRoute(const std::string& reference) {
	size_t first=0;for(int i=0;i<10;++i)first=reference.find(':',first)+1;
	std::string url=reference.substr(first,reference.find(':',first)-first);
	for(size_t at=0;(at=url.find("%3a",at))!=std::string::npos;)url.replace(at,3,":");
	auto client=curl_easy_init();assert(client);std::string response;
	curl_easy_setopt(client,CURLOPT_URL,url.c_str());
	curl_easy_setopt(client,CURLOPT_TIMEOUT,5L);
	curl_easy_setopt(client,CURLOPT_WRITEFUNCTION,+[](char* data,size_t a,size_t b,void* context)->size_t {
		static_cast<std::string*>(context)->append(data,a*b);return a*b;
	});
	curl_easy_setopt(client,CURLOPT_WRITEDATA,&response);
	assert(curl_easy_perform(client)==CURLE_OK);long status=0;
	curl_easy_getinfo(client,CURLINFO_RESPONSE_CODE,&status);curl_easy_cleanup(client);
	assert(status==200 && response=="fixture-stream");
}
int main(int argc, char** argv) {
	if (argc != 5) return 2;
	using namespace MagicBoxDrawing;
	assert(adjacentTab(1,1)==5 && adjacentTab(5,1)==RadioTab && adjacentTab(RadioTab,1)==2);
	assert(adjacentTab(0,-1)==4 && adjacentTab(2,-1)==RadioTab && adjacentTab(RadioTab,-1)==5);
	int tab=0; for(size_t i=0;i<tabs.size();++i) tab=adjacentTab(tab,1); assert(tab==0);
	fs::path root = argv[1]; fs::create_directories(root);
	root = fs::canonical(root);
	Paths p; p.data = argv[2]; p.account = (root/"private/account.json").string(); p.favorites = (root/"favorites/favorites.json").string(); p.cache = (root/"cache").string(); p.channels = (root/"channels.json").string();
	p.nostaljiAccount = (root/"nostalji/account.json").string();
	p.numbers = (root/"list-ids/numbers").string();
	p.radioHistory = (root/"radio/recent.json").string();
	p.gamesConfig=(root/"games-paths.json").string();
	fs::create_directories(root/"games/cps1");
	{std::ofstream f(root/"games/cps1/sf2.zip");f<<"fixture";}
	fs::create_directories(root/"videos/cps1");
	{std::ofstream f(root/"videos/cps1/sf2.mp4");f<<"fixture";}
	{std::ofstream f(p.gamesConfig);f<<"{\"roots\":[\""<<(root/"games").string()<<"\"]}";}
	p.media=(root/"media").string();p.mediaMounts=(root/"devices").string();p.settings=(root/"settings").string();
	fs::create_directories(fs::path(p.media)/"Türkçe klasör");fs::create_directories(p.mediaMounts);
	for(const auto& name:{"film.MP4","kayit.ts","muzik.mp3","ignore.txt","kayit.ts.cuts",".hidden.mp4"}) { std::ofstream file(fs::path(p.media)/name);file<<"fixture"; }
	{ std::ofstream file(fs::path(p.media)/"kayit.ts.meta");file<<"service\nKayıt başlığı\n"; }
	const std::string user = "fixture-user", password = "fixture-password";
	const std::string provider = std::string("http://127.0.0.1:") + argv[3];
	assert(Model::digest("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
	assert(Model::quote("a/b: c") == "a%2Fb%3A%20c");
	assert(Model::normalize({"example.org/player_api.php/", "a", "b", ""}).url == "http://example.org");
	for (const auto& invalid : {"ftp://host", "http://user:password@host", "http://host?secret=a", "http://host\nother"}) {
		bool rejected = false; try { Model::normalize({invalid,"a","b",""}); } catch (...) { rejected = true; } assert(rejected);
	}
	{
		Paths fixture = p;
		fixture.data = (root/"radio-order").string();
		fixture.numbers = (root/"radio-order-ids/numbers").string();
		fs::create_directory(fixture.data);
		const std::vector<std::string> input = {"Radyo 10", "İzmir FM", "Çam FM", "Isparta FM", "Radyo 2", "Can FM"};
		auto writeStations = [&](const std::vector<size_t>& order, const std::vector<std::string>& names) {
			std::ofstream file(fs::path(fixture.data)/"radio.json");
			file << "{\"stations\":[";
			for (size_t position = 0; position < order.size(); ++position) {
				const auto i = order[position];
				if (position) file << ',';
				file << "{\"group\":\"radio\",\"reference\":\"https://example.org/radio\",\"id\":\"00000000-0000-0000-0000-00000000000"
					 << i << "\",\"name\":\"" << names[i] << "\"}";
			}
			file << "]}";
		};
		writeStations({0, 1, 2, 3, 4, 5}, input);
		Model model(fixture);
		auto radio = wait([&](auto callback) { model.request("radio", callback); });
		const std::vector<std::string> expected = {"Can FM", "Çam FM", "Isparta FM", "İzmir FM", "Radyo 2", "Radyo 10"};
		assert(radio->error.empty() && radio->rows.size() == expected.size());
		std::map<std::string, unsigned> original;
		for (size_t i = 0; i < expected.size(); ++i) {
			assert(radio->rows[i].name == expected[i] && radio->rows[i].number == i + 1);
			original.emplace(radio->rows[i].key, radio->rows[i].number);
		}
		auto renamed = input;
		renamed[0] = "Ada FM";
		renamed[1] = "Arşiv FM";
		renamed.push_back("Yeni FM");
		writeStations({6, 5, 4, 3, 2, 0}, renamed);
		{
			Model restored(fixture);
			auto reordered = wait([&](auto callback) { restored.request("radio", callback); });
			assert(reordered->rows.front().name == "Ada FM" && reordered->rows.front().number == 6);
			for (const auto& row : reordered->rows) {
				const auto previous = original.find(row.key);
				assert(row.number == (previous == original.end() ? 7 : previous->second));
			}
		}
		writeStations({1, 6}, renamed);
		auto returned = wait([&](auto callback) { model.request("radio", callback, true); });
		assert(returned->rows.size() == 2 && returned->rows[0].number == 4 && returned->rows[1].number == 7);
		std::ofstream(fixture.numbers, std::ios::binary) << "invalid number data";
		Model corrupted(fixture);
		auto readable = wait([&](auto callback) { corrupted.request("radio", callback); });
		assert(readable->rows.size() == 2 && readable->rows[0].number == 0 && !readable->error.empty());
		assert(contents(fixture.numbers) == "invalid number data");
	}
	{
		Model model(p);
		auto radio = wait([&](auto callback) { model.request("radio", callback); });
		assert(radio->error.empty() && radio->title == "Radyo" && radio->rows.size() >= 8);
		const auto recent = [](Model& source) {
			return wait([&](auto callback) { source.request("radio:recent", callback); });
		};
		auto recentPage = recent(model);
		assert(recentPage->title == "Recent" && recentPage->rows.empty());
		std::vector<Row> listened;
		for (const auto& row : radio->rows) {
			if (!row.playable()) continue;
			assert(wait([&](auto callback) { model.recordRadioPlay(row.id, callback); })->error.empty());
			listened.push_back(row);
			if (listened.size() == 22) break;
		}
		assert(listened.size() == 22);
		recentPage = recent(model);
		assert(recentPage->error.empty() && recentPage->rows.size() == 20);
		for (size_t index = 0; index < recentPage->rows.size(); ++index) {
			const auto& expected = listened[listened.size() - index - 1];
			assert(recentPage->rows[index].key == expected.key && recentPage->rows[index].number == expected.number);
		}
		const auto replayed = listened[10];
		assert(wait([&](auto callback) { model.recordRadioPlay(replayed.id, callback); })->error.empty());
		{
			Model restored(p);
			recentPage = recent(restored);
			assert(recentPage->rows.size() == 20 && recentPage->rows[0].id == replayed.id);
			assert(recentPage->rows[1].id == listened.back().id);
			assert(std::count_if(recentPage->rows.begin(), recentPage->rows.end(),
				[&](const Row& row) { return row.id == replayed.id; }) == 1);
		}
		std::set<unsigned> stationNumbers;
		for (const auto& row : radio->rows) assert(row.number && stationNumbers.insert(row.number).second);
		assert(radio->numberDigits == 4);
		auto provinces = wait([&](auto callback) { model.request("radio:provinces", callback); });
		assert(provinces->error.empty() && provinces->rows.size() == 81);
		std::set<std::string> provinceIds;
		for (const auto& province : provinces->rows) {
			assert(province.kind == "radio-province" && provinceIds.insert(province.id).second);
			assert(!province.name.empty() && province.detail != "0 istasyon");
		}
		auto kocaeli = wait([&](auto callback) { model.request("radio:province:41", callback); });
		assert(kocaeli->error.empty() && kocaeli->title == "Radyo · Kocaeli" && kocaeli->rows.size() >= 3);
		for (const auto& row : kocaeli->rows) {
			assert(row.province == "41" && row.name.rfind("Kocaeli - ", 0) == 0);
			const auto original = std::find_if(radio->rows.begin(), radio->rows.end(), [&](const Row& item) { return item.key == row.key; });
			assert(original != radio->rows.end() && original->number == row.number);
		}
		for (const auto* name : {"Kocaeli - Radyo Mavi", "Kocaeli - Raks FM", "Kocaeli - Radyo Şahin"}) {
			auto station = std::find_if(kocaeli->rows.begin(), kocaeli->rows.end(), [&](const Row& row) { return row.name == name; });
			assert(station != kocaeli->rows.end());
			if (station->name == "Kocaeli - Radyo Şahin")
				assert(station->kind == "radio-unavailable" && model.service(*station).empty());
			else
				assert(station->playable());
			assert(!station->picon.empty() && fs::is_regular_file(fs::path(p.data) / "assets/radio-logos" / station->picon));
		}
		const auto local = kocaeli->rows.back();
		const auto assertRegular = [](const Page& page, const Page& catalog) {
			assert(page.rows.size() == catalog.rows.size() + page.shortcutEnd());
			if (catalog.key == "radio") {
				assert(page.shortcutStart == 1 && page.rows.front().name == "Recent");
				assert(!page.isShortcut(0) && !page.rows.front().number);
			}
			for (size_t index = 0; index < catalog.rows.size(); ++index) {
				const auto& row = page.rows[page.shortcutEnd() + index];
				assert(row.key == catalog.rows[index].key && row.number == catalog.rows[index].number);
			}
		};
		assert(wait([&](auto callback) { model.toggle(local, callback); })->error.empty());
		const auto localWithShortcut = model.radioPage(*kocaeli);
		assert(localWithShortcut->shortcutCount == 1 && localWithShortcut->rows.front().key == local.key);
		assert(localWithShortcut->rows.front().number == local.number && model.favorite(localWithShortcut->rows.back()));
		assertRegular(*localWithShortcut, *kocaeli);
		const auto radioWithShortcut = model.radioPage(*radio);
		assert(radioWithShortcut->shortcutCount == 1 && radioWithShortcut->rows[1].key == local.key);
		assertRegular(*radioWithShortcut, *radio);
		auto ardahan = wait([&](auto callback) { model.request("radio:province:75", callback); });
		assert(ardahan->error.empty() && !ardahan->rows.empty());
		const auto otherProvince = model.radioPage(*ardahan);
		assert(otherProvince->shortcutCount == 0 && otherProvince->rows.size() == ardahan->rows.size());
		assert(wait([&](auto callback) { model.toggle(localWithShortcut->rows.front(), callback); })->error.empty());
		assert(model.radioPage(*kocaeli)->shortcutCount == 0 && !model.favorite(local));
		const auto a = radio->rows[2], b = radio->rows[7];
		assert(a.radio() && a.playable() && model.service(a).rfind("4097:0:2:", 0) == 0);
		assert(wait([&](auto callback) { model.toggle(b, callback); })->error.empty());
		assert(wait([&](auto callback) { model.toggle(a, callback); })->error.empty());
		{
			Model restored(p);
			auto reloaded = wait([&](auto callback) { restored.request("radio", callback); });
			auto ordered = restored.radioPage(*reloaded);
			assert(ordered->shortcutCount == 2);
			assert(ordered->rows[1].key == a.key && ordered->rows[2].key == b.key);
			assert(ordered->rows[1].number == a.number && ordered->rows[2].number == b.number);
			assertRegular(*ordered, *radio);
			auto favorites = wait([&](auto callback) { restored.request("favorites", callback); });
			assert(favorites->rows.size() == 2 && restored.service(favorites->rows[0]) == model.service(b));
			assert(favorites->rows[0].number == b.number && favorites->rows[1].number == a.number);
		}
		assert(wait([&](auto callback) { model.toggle(a, callback); })->error.empty());
		assert(model.radioPage(*radio)->rows[1].key == b.key);
		assert(wait([&](auto callback) { model.toggle(b, callback); })->error.empty());
		auto unpinned = model.radioPage(*radio);
		assert(unpinned->shortcutCount == 0);
		assertRegular(*unpinned, *radio);
		auto games=wait([&](auto callback){model.request("games",callback);});
		assert(games->rows.size()==12 && games->rows[0].group=="cps1" && games->rows[2].group=="cps3" && games->rows[3].group=="neogeo" && games->rows[4].group=="amiga" && games->rows[5].group=="c64" && games->rows[6].group=="sega" && games->rows[7].group=="atari" && games->rows[8].group=="openbor" && games->rows[9].group=="snes" && games->rows[9].name=="SNES" && games->rows[10].group=="megadrive" && games->rows[11].kind=="games-settings" && games->rows[11].name=="Settings");
		auto cps=wait([&](auto callback){model.request("games:cps1",callback);});
        fs::create_directories(root/"games/amiga");fs::create_directories(root/"games/c64");
        for(const auto& name:{"Silkworm.ADF","wrong.zip"}){std::ofstream f(root/"games/amiga"/name);f<<"fixture";}
        for(const auto& name:{"River Raid.D64","Boulder Dash.t64","wrong.zip"}){std::ofstream f(root/"games/c64"/name);f<<"fixture";}
        auto amiga=wait([&](auto callback){model.request("games:amiga",callback);});
        assert(amiga->error.empty() && amiga->rows.size()==1 && amiga->rows[0].name=="Silkworm" && amiga->rows[0].extension==".ADF");
        assert(amiga->rows[0].gameVideo.empty());
        fs::create_directories(root/"snaps/amiga");
        { std::ofstream file(root/"games/amiga/Banshee.LHA"); file << "fixture"; }
        { std::ofstream file(root/"snaps/amiga/Banshee.png"); file << "fixture"; }
        auto refreshedAmiga=wait([&](auto callback){model.request("games:amiga",callback);});
        assert(refreshedAmiga->error.empty() && refreshedAmiga->rows.size()==2);
        assert(refreshedAmiga->rows[0].name=="Banshee" && refreshedAmiga->rows[0].extension==".LHA");
        assert(refreshedAmiga->rows[0].gameSnap==(root/"snaps/amiga/Banshee.png").string());
        assert(model.service(refreshedAmiga->rows[0])==(root/"games/amiga/Banshee.LHA").string());
        assert(refreshedAmiga->rows[1].name=="Silkworm");
        assert(refreshedAmiga->rows[1].number==amiga->rows[0].number);
        assert(refreshedAmiga->rows[0].number!=amiga->rows[0].number);
        auto c64=wait([&](auto callback){model.request("games:c64",callback);});
        assert(c64->error.empty() && c64->rows.size()==2 && c64->rows[1].name=="River Raid");
        fs::create_directories(root/"games/snes");
        for (const auto &name : {"Cartridge.SFC", "ignored.zip", "gamelist.xml"}) {
            std::ofstream file(root/"games/snes"/name);
            file << "fixture";
        }
        { std::ofstream file(root/"games/outside.smc"); file << "fixture"; }
        auto snes = wait([&](auto callback) { model.request("games:snes", callback); });
        assert(snes->error.empty() && snes->title=="Games · SNES" && snes->rows.size()==1);
        assert(snes->rows[0].group=="snes" && snes->rows[0].name=="Cartridge" &&
               model.service(snes->rows[0])==(root/"games/snes/Cartridge.SFC").string());
        { std::ofstream file(root/"games/snes/Second.smc"); file << "fixture"; }
        auto refreshedSnes = wait([&](auto callback) { model.request("games:snes", callback); });
        assert(refreshedSnes->rows.size()==2 && refreshedSnes->rows[1].name=="Second");
        fs::create_directories(root/"games/sega");
        {std::ofstream f(root/"games/sega/shdancer.zip");f<<"fixture";}
        {std::ofstream f(root/"games/sega/ignored.adf");f<<"fixture";}
        auto sega=wait([&](auto callback){model.request("games:sega",callback);});
        assert(sega->error.empty()&&sega->rows.size()==1&&sega->rows[0].group=="sega"&&sega->rows[0].id=="shdancer");
        fs::create_directories(root/"games/atari");
        {std::ofstream f(root/"games/atari/atetris.zip");f<<"fixture";}
        {std::ofstream f(root/"games/atari/ignored.adf");f<<"fixture";}
        auto atari=wait([&](auto callback){model.request("games:atari",callback);});
        assert(atari->error.empty() && atari->rows.size()==1 && atari->rows[0].id=="atetris" && atari->title=="Games · Atari Arcade");
        auto bad=wait([&](auto callback){model.request("games:../amiga",callback);});assert(!bad->error.empty());
        assert(cps->error.empty() && cps->rows.size()==1 && cps->rows[0].id=="sf2");
		assert(cps->rows[0].kind=="game-file" && !cps->rows[0].playable());
		assert(model.service(cps->rows[0])==(root/"games/cps1/sf2.zip").string());
		assert(cps->rows[0].gameVideo==(root/"videos/cps1/sf2.mp4").string());
		auto emptyCore=wait([&](auto callback){model.request("games:cps2",callback);});
		assert(emptyCore->rows.empty() && !emptyCore->error.empty());

		auto media=wait([&](auto callback){model.request("media",callback);});
		assert(media->error.empty() && media->rows.size()==5);
		assert(media->rows[0].kind=="media-folder" && media->rows[1].name=="Türkçe klasör");
		auto recording=std::find_if(media->rows.begin(),media->rows.end(),[](const Row& row){return row.name=="Kayıt başlığı";});
		assert(recording!=media->rows.end() && model.service(*recording)==(fs::path(p.media)/"kayit.ts").string());
		assert(!recording->playable() && !model.favorite(*recording));
		auto folder=wait([&](auto callback){model.request("media:"+media->rows[1].reference,callback);});
		assert(folder->error.empty() && folder->rows.size()==1 && folder->rows[0].kind=="media-folder");
		{ std::ofstream file(fs::path(p.media)/"new.mkv");file<<"fixture"; }
		auto cachedMedia=wait([&](auto callback){model.request("media",callback);});assert(cachedMedia->rows.size()==5);
		auto refreshedMedia=wait([&](auto callback){model.request("media",callback,true);});assert(refreshedMedia->rows.size()==6);
		{ std::ofstream file(p.settings);file<<"config.EMC.movie_homepath="<<p.mediaMounts<<"\n"; }
		auto configuredMedia=wait([&](auto callback){model.request("media",callback,true);});assert(configuredMedia->error.empty() && configuredMedia->rows.size()==1);
		auto invalidMedia=wait([&](auto callback){model.request("media:relative",callback);});assert(!invalidMedia->error.empty());
		auto tv = wait([&](auto callback) { model.request("tv", callback); });
		assert(tv->error.empty()); assert(tv->rows.size() == 265); assert(tv->rows[0].group == "tv");
		std::ifstream expectedKeys(argv[4]);std::string expectedKey;
		for(const auto& row:tv->rows) { assert(bool(std::getline(expectedKeys,expectedKey)));assert(row.key==expectedKey); }
		assert(model.service(tv->rows[0]).rfind("1:0:",0) == 0);
		auto login = wait([&](auto callback) { model.request("iptv", callback); });
		assert(login->rows.size() == 1 && login->rows[0].kind == "login");
		auto nostaljiLogin = wait([&](auto callback) { model.request("nostalji", callback); });
		assert(nostaljiLogin->rows.size() == 1 && nostaljiLogin->rows[0].kind == "nostalji-login");
		auto auth = wait([&](auto callback) { model.saveAccount({provider,user,password,"ts"},callback); }); assert(auth->error.empty()); assert(model.hasAccount());
		struct stat mode; assert(stat(p.account.c_str(),&mode) == 0 && (mode.st_mode & 0777) == 0600);
		auto home = wait([&](auto callback) { model.request("iptv",callback); }); assert(home->error.empty());
		assert(home->rows.size() == 5); assert(home->rows[0].name == "Türk Ulusal"); assert(home->rows[1].name == "Spor"); assert(home->rows[2].name == "Haber");
		auto streams = wait([&](auto callback) { model.request("streams:live:1",callback); }); assert(streams->error.empty() && streams->rows.size() == 2);
		auto live = streams->rows[0]; assert(live.key.rfind("iptv:",0) == 0); assert(model.service(live).find("/live/fixture-user/fixture-password/100.ts") != std::string::npos);
		auto privateAccount = contents(p.account);
		for (const auto& candidate : {"nostalji-missing", "nostalji-duplicate", "nostalji-fixture"}) {
			auto saved = wait([&](auto callback) { model.saveAccount({provider,candidate,"separate-secret","ts"},callback,true); });
			assert(saved->key == "nostalji-account-change" && saved->error.empty());
			auto channel = wait([&](auto callback) { model.request("nostalji",callback,true); });
			if (std::string(candidate) != "nostalji-fixture") { assert(!channel->error.empty() && channel->rows.empty()); continue; }
			assert(channel->error.empty() && channel->rows.size() == 1 && channel->rows[0].name == "Nostalji TV");
			assert(model.service(channel->rows[0]).find("/live/nostalji-fixture/separate-secret/777?output_format=ts") != std::string::npos);
			assert(model.service(live).find("/live/fixture-user/fixture-password/100.ts") != std::string::npos);
			playableRoute(model.service(channel->rows[0]));
			playableRoute(model.service(live));
			wait([&](auto callback) { model.toggle(channel->rows[0],callback); });
			auto mixed = wait([&](auto callback) { model.request("favorites",callback); });
			assert(mixed->rows.size() == 1 && model.service(mixed->rows[0]) == model.service(channel->rows[0]));
			assert(contents(p.favorites).find("separate-secret") == std::string::npos);
			wait([&](auto callback) { model.toggle(channel->rows[0],callback); });
		}
		assert(contents(p.account) == privateAccount);
		assert(stat(p.nostaljiAccount.c_str(),&mode) == 0 && (mode.st_mode & 0777) == 0600);
		wait([&](auto callback) { model.toggle(live, callback); }); assert(model.favorite(live));
		wait([&](auto callback) { model.toggle(tv->rows[0], callback); }); assert(model.favorite(tv->rows[0]));
		auto pending=std::find_if(tv->rows.begin(),tv->rows.end(),[](const Row& row) { return row.reference.empty(); });assert(pending!=tv->rows.end());
		wait([&](auto callback) { model.toggle(*pending,callback); });
		{ Model restored(p);wait([&](auto callback) { restored.request("favorites",callback); });assert(restored.favorite(*pending)); }
		wait([&](auto callback) { model.toggle(*pending,callback); });
		auto favorites = wait([&](auto callback) { model.request("favorites",callback); }); assert(favorites->rows.size() == 2);
		assert(favorites->rows[0].number == live.number && favorites->rows[1].number == tv->rows[0].number);
		assert(favorites->rows[0].number != favorites->rows[1].number);
		assert(contents(p.favorites).find(user) == std::string::npos); assert(contents(p.favorites).find(password) == std::string::npos); assert(contents(p.favorites).find(provider) == std::string::npos);
		for (const auto& file : fs::directory_iterator(p.cache)) { auto text = cacheContents(file.path()); assert(text.find(user) == std::string::npos && text.find(password) == std::string::npos && text.find(provider) == std::string::npos && text.find("separate-secret") == std::string::npos && text.find("nostalji-fixture") == std::string::npos); }
		wait([&](auto callback) { model.toggle(live,callback); }); assert(!model.favorite(live));
		auto series = wait([&](auto callback) { model.request("series:series:500",callback); }); assert(series->error.empty() && series->rows.size() == 2); assert(series->rows[0].children[0].group == "episode");
		auto seriesList = wait([&](auto callback) { model.request("streams:series:1",callback); });
		assert(seriesList->error.empty() && seriesList->rows.size() == 1 && seriesList->rows[0].number);
		{
			Model restored(p);
			auto cached = wait([&](auto callback) { restored.request("streams:series:1",callback); });
			assert(cached->rows.size() == 1 && cached->rows[0].number == seriesList->rows[0].number);
		}
		wait([&](auto callback) { model.request("iptv",callback); });
		auto start = Clock::now(); for (int i=0;i<10000;++i) assert(model.cached("iptv"));
		double elapsed = std::chrono::duration<double,std::milli>(Clock::now()-start).count(); assert(elapsed < 500);
		std::cout << "native_cache_10000_lookups_ms=" << elapsed << '\n';
		for(int i=1;i<=110;++i) { auto page=wait([&](auto callback) { model.request("streams:live:"+std::to_string(i),callback); });assert(page->error.empty()); }
		size_t files=0,bytes=0;for(const auto& entry:fs::directory_iterator(p.cache)) { ++files;bytes+=fs::file_size(entry.path()); }
		assert(files<=96 && bytes<=2*1024*1024);
	}
	// Same-boot receiver cache survives a GUI/model restart; favorites are durable.
	{
		Model model(p); auto home = wait([&](auto callback) { model.request("iptv",callback); }); assert(home->rows.size() == 5);
		auto favorites = wait([&](auto callback) { model.request("favorites",callback); }); assert(favorites->rows.size() == 1 && favorites->rows[0].group == "tv");
	}
	std::ofstream(p.favorites) << "{damaged";
	{
		Model model(p); auto tv = wait([&](auto callback) { model.request("tv",callback); });
		auto error = wait([&](auto callback) { model.toggle(tv->rows[0],callback); }); assert(!error->error.empty()); assert(contents(p.favorites) == "{damaged");
	}
	std::cout << "PASS native model: catalog, login, folders, streams, seasons, cache, privacy, persistence, corruption preservation\n";
}
