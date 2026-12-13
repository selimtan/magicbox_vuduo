/* Real native configuration and authorization tests; no Python runtime. */
#include <lib/magicbox/config.h>
#include <lib/magicbox/frontpanel.h>
#include <lib/magicbox/utf8.h>
#include <lib/magicbox/keyboard.h>
#include <lib/magicbox/schedule.h>
#include <cstdlib>
#include <lib/magicbox/nativeconfig.h>
#include <lib/magicbox/playback.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

int main() {
	char directory[] = "/tmp/magicbox-runtime-XXXXXX";
	assert(mkdtemp(directory));
	const std::string path = std::string(directory) + "/settings";
	{ std::ofstream out(path); out << "# keep this comment\nconfig.EMC.movie_homepath=/media/private/example\nconfig.volume=18\nconfig.unknown=preserve\n"; }
	chmod(path.c_str(), 0600);
	MagicBox::Settings settings(path), other(path);
	assert(settings.integer("config.volume") == 18);
	assert(settings.integer("config.absent", 23) == 23);
	settings.update({{"config.volume", "26"}, {"config.new", "True"}});
	other.update({{"config.other", "value"}});
	settings.reload();
	assert(settings.integer("config.volume") == 26);
	assert(settings.boolean("config.new"));
	assert(settings.get("config.EMC.movie_homepath") == "/media/private/example");
	assert(settings.get("config.unknown") == "preserve");
	assert(settings.get("config.other") == "value");
	const char *scanlines = "config.magicbox.games.scanlines";
	assert(!settings.boolean(scanlines));
	settings.update({{scanlines, "True"}});
	assert(MagicBox::Settings(path).boolean(scanlines));
	settings.update({{scanlines, "False"}});
	assert(!MagicBox::Settings(path).boolean(scanlines));
	struct stat mode{}; assert(stat(path.c_str(), &mode) == 0 && (mode.st_mode & 0777) == 0600);
	bool refused = false;
	try { settings.update({{"config.bad", "text\nconfig.volume=0"}}); } catch (const std::runtime_error&) { refused = true; }
	assert(refused && settings.integer("config.volume") == 26);
	eMagicBoxConfig backend(path);
	assert(eConfigManager::getConfigValue("config.usage.timeshift_path")=="/media/hdd/");
	assert(eConfigManager::getConfigValue("config.osd.language")=="tr_TR");
	assert(eConfigManager::getConfigBoolValue("config.autolanguage.audio_usecache"));
	assert(MagicBox::repairUTF8("Türkçe",8)=="Türkçe");
	assert(MagicBox::repairUTF8("a\xff" "b",3)=="ab");
	assert(MagicBox::repairUTF8("a\xe2\x82" "b",4)=="ab");
	assert(MagicBox::repairUTF8("a\xed\xa0\x80" "b",5)=="ab");
	assert(MagicBox::repairUTF8("a\xf4\x90\x80\x80" "b",6)=="ab");
	assert(MagicBox::repairUTF8("a\xe2\x82",3)=="a");
	MagicBox::FrontPanelText panel;
	assert(panel.setTitle("", "\tİzmir Şükrü\n"));
	assert(panel.frame() == "Izmir Sukru     " && !panel.scrolls());
	assert(!panel.setTitle("", "\tİzmir Şükrü\n"));
	assert(panel.setTitle("", "Kıyı Türkçe"));
	assert(panel.frame() == "Kiyi Turkce     ");
	assert(panel.setTitle("", "Street Fighter II"));
	assert(panel.frame() == "Street Fighter I" && panel.scrolls() && panel.atEdge());
	panel.advance();
	assert(panel.frame() == "treet Fighter II" && panel.atEdge());
	assert(!panel.setTitle("", "Street Fighter II") && panel.frame() == "treet Fighter II");
	panel.advance();
	assert(panel.frame() == "Street Fighter I");
	assert(panel.setTitle("RADYO", "Kral FM") && panel.frame() == "RADYO: Kral FM  " && !panel.scrolls());
	assert(panel.setTitle("GAMES", "1941 - Counter Attack"));
	assert(panel.frame() == "GAMES: 1941 - Co" && panel.scrolls() && panel.atEdge());
	panel.advance();
	assert(panel.frame() == "GAMES: 941 - Cou" && !panel.atEdge());
	assert(!panel.setTitle("GAMES", "1941 - Counter Attack") && panel.frame() == "GAMES: 941 - Cou");
	assert(panel.setTitle("RADYO", "") && panel.frame() == "RADYO           " && !panel.scrolls());
	const auto keyboard=MagicBox::keyboardCharacters(false)+MagicBox::keyboardCharacters(true);
	for(int code=32;code<127;++code)assert(keyboard.find(static_cast<char>(code))!=std::string::npos);
	setenv("TZ","UTC",1);tzset();
	auto epoch=[](int year,int month,int day,int hour,int minute){tm date{};date.tm_year=year-1900;date.tm_mon=month-1;date.tm_mday=day;date.tm_hour=hour;date.tm_min=minute;date.tm_isdst=-1;return mktime(&date);};
	const auto now=epoch(2026,11,16,10,0);
	assert(MagicBox::nextRepeatedStart(epoch(2026,10,5,9,15),now,1)==epoch(2026,11,23,9,15));
	assert(MagicBox::nextRepeatedStart(epoch(2026,10,5,14,0),now,1)==epoch(2026,11,16,14,0));
	assert(MagicBox::nextRepeatedStart(epoch(2026,10,5,9,15),now,2)==epoch(2026,11,17,9,15));
	assert(!MagicBox::nextRepeatedStart(now,now,0));
	assert(MagicBox::recordingTitle("TR | Haber: HD/1")=="TR _ Haber_ HD_1");
	std::string longTitle;for(int i=0;i<100;++i)longTitle+="İ";const auto title=MagicBox::recordingTitle(longTitle);
	assert(title.size()<=160&&MagicBox::repairUTF8(title.data(),title.size())==title);
	using Gate = MagicBox::PlaybackApproval;
	Gate gate;
	gate.tabChanged(5);
	assert(gate.request("private-reference", true, false, true, true) == Gate::Step::Pin);
	auto pin = gate.token();
	assert(gate.answer(pin, true, true) == Gate::Step::Timeshift);
	gate.tabChanged(2); gate.tabChanged(5);
	assert(gate.answer(pin, true, false) == Gate::Step::None && !gate.ready(pin));
	assert(gate.request("private-reference", true, false, true, false) == Gate::Step::Pin);
	pin = gate.token();
	assert(gate.answer(pin, true, false) == Gate::Step::Play && gate.ready(pin));
	assert(gate.request("second-reference", false, true, true, false) == Gate::Step::BlockedPreview);
	assert(!gate.ready(pin));
	assert(gate.request("second-reference", false, true, false, true) == Gate::Step::BlockedPreview);
	assert(gate.request("second-reference", true, false, false, true) == Gate::Step::Timeshift);
	auto timeshift = gate.token();
	assert(gate.answer(timeshift, false, true) == Gate::Step::None && !gate.ready(timeshift));
	assert(gate.request("second-reference", true, false, false, false) == Gate::Step::Play);
	auto current = gate.token();
	assert(gate.ready(current) && gate.ready(current)->reference == "second-reference");
	gate.cancel(); assert(!gate.ready(current));
	unlink(path.c_str()); unlink((path + ".magicbox-lock").c_str()); rmdir(directory);
	std::cout << "PASS native C++ settings preservation, atomic updates, permissions and PIN/timeshift tab-generation guards, recurrence across missed weeks and safe recording titles\n";
}
