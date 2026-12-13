#include <lib/gui/emagicboxframe.h>
#include <lib/gui/emagicboxdrawing.h>
#include <lib/gdi/epng.h>
#include <lib/gdi/gfont.h>
#include <lib/gui/ewidgetdesktop.h>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <vector>
#include <array>
#include <map>

namespace MagicBoxDrawing {
namespace {
bool useScartLayout = false;
}
bool scartLayout() { return useScartLayout; }
void setScartLayout(bool enabled) { useScartLayout = enabled; }

gFont *Layout::font(int points, bool symbol) const {
	if (scart)
		return scartFont(points * 576 / 720);
	const char *family = symbol ? "DejaVuSans" : "MagicBox";
	const int pixels = points * canvas.height() / 720;
	return new gFont(family, pixels);
}

gFont *Layout::scartFont(int pixels) const {
	std::string family = "DejaVuSans";
	family += gFont::wideSuffix;
	return new gFont(family, pixels * canvas.height() / 576);
}

void scartHeader(gPainter &painter, const Layout &layout, int activeTab) {
	constexpr std::array<Tab, tabs.size()> scartTabs{{
		{0, "TV", 36, 52}, {1, "IPTV", 88, 63}, {5, "Nostalji TV", 151, 113},
		{RadioTab, "Radyo", 264, 83}, {2, "Medya", 347, 80}, {6, "Games", 427, 82},
		{3, "Favoriler", 509, 113}, {4, "Ayarlar", 622, 110}
	}};
	painter.setFont(layout.scartFont(21));
	painter.setForegroundColor(gRGB(0xf3f6fb));
	painter.renderText(layout.scartBox(36, 23, 696, 31), "Magic Box OS", gPainter::RT_VALIGN_CENTER | gPainter::RT_BLEND);
	painter.setFont(layout.scartFont(17));
	for (const auto &tab : scartTabs) {
		const bool selected = tab.id == activeTab;
		painter.setForegroundColor(gRGB(selected ? 0x244d6f : 0x162535));
		painter.fill(layout.scartBox(tab.x, 59, tab.width - 3, 36));
		if (selected) {
			painter.setForegroundColor(gRGB(0xffd356));
			painter.fill(layout.scartBox(tab.x, 92, tab.width - 3, 3));
		}
		painter.setForegroundColor(gRGB(selected ? 0xffffff : 0xc8d9e8));
		painter.renderText(layout.scartBox(tab.x, 59, tab.width - 3, 32), tab.label,
			gPainter::RT_HALIGN_CENTER | gPainter::RT_VALIGN_CENTER | gPainter::RT_BLEND);
	}
}

gPixmap *smoothPixmap(gPixmap *source, const eSize &target) {
	if (!source || target.width() <= 0 || target.height() <= 0) return nullptr;
	const auto surface = source->surface;
	if (!surface || surface->x <= 0 || surface->y <= 0) return nullptr;
	std::vector<uint8_t> expanded;
	const uint8_t *pixels = static_cast<const uint8_t*>(surface->data);
	int stride = surface->stride;
	if (surface->bpp == 8) {
		stride = surface->x * 4;
		expanded.resize(stride * surface->y);
		for (int y = 0; y < surface->y; ++y) for (int x = 0; x < surface->x; ++x) {
			const int index = pixels[y * surface->stride + x];
			const gRGB color = surface->clut.data && index < surface->clut.colors
				? surface->clut.data[index] : gRGB(index, index, index);
			uint8_t *pixel = expanded.data() + y * stride + x * 4;
			pixel[0] = color.b; pixel[1] = color.g; pixel[2] = color.r; pixel[3] = 255 - color.a;
		}
		pixels = expanded.data();
	} else if (surface->bpp != 32) return nullptr;
	auto result = new gPixmap(target, 32, gPixmap::accelNever);
	resizeArea(pixels, surface->x, surface->y, stride,
		static_cast<uint8_t*>(result->surface->data), target.width(), target.height(), result->surface->stride);
	return result;
}

void selectedTab(gPainter &painter, const Tab &tab, const Layout &layout) {
	// Rasterize each width once, directly at the output size. No scaled blits.
	static std::map<int, ePtr<gPixmap>> tabs;
	static eSize cachedSize;
	const auto available = layout.box(0, 0, 1280, 720).size();
	if (available != cachedSize) {
		tabs.clear();
		cachedSize = available;
	}
	const auto bounds = layout.box(tab.x, 126, tab.width + 7, 44);
	auto &texture = tabs[tab.width];
	if (!texture) {
		const std::string path = "/usr/share/enigma2/magicbox/assets/tab-selected-" + std::to_string(tab.width) + ".svg";
		loadSVG(texture, path.c_str(), 0, bounds.width(), bounds.height());
		if (texture) getDesktop(0)->makeCompatiblePixmap(*texture);
	}
	if (texture) painter.blit(texture, bounds.topLeft(), eRect(), gPainter::BT_ALPHABLEND);
}
}

std::string eMagicBoxUpdates::validateSources() {
	const std::set<std::string> expected = {
		"https://45.87.174.241:8448/feeds/magicbox-2/vuduo/all",
		"https://45.87.174.241:8448/feeds/magicbox-2/vuduo/mips32el",
		"https://45.87.174.241:8448/feeds/magicbox-2/vuduo/vuduo"
	};
	std::set<std::string> actual;
	try {
		std::vector<std::string> files{"/etc/opkg.conf"};
		for (const auto& entry : std::filesystem::directory_iterator("/etc/opkg")) if (entry.path().extension()==".conf") files.push_back(entry.path());
		for (const auto& file : files) {
			std::ifstream stream(file); std::string line;
			while (std::getline(stream,line)) {
				std::istringstream input(line); std::string type,name,url;
				input>>type; if(type!="src" && type!="src/gz")continue;
				input>>name>>url;
				if(!expected.count(url) || !actual.insert(url).second)return "Güncelleme deposu Magic Box OS yapılandırmasıyla eşleşmiyor.";
			}
		}
	} catch(const std::exception&) { return "Magic Box güncelleme yapılandırması okunamadı."; }
	return actual==expected ? "" : "Magic Box güncelleme depoları eksik.";
}

namespace {
ePtr<gPixmap> &cachedBackground() {
	static ePtr<gPixmap> background;
	return background;
}
}
gPixmap *magicBoxBackground(int width) {
	static int backgroundWidth = 0;
	auto &background = cachedBackground();
	if (!background || backgroundWidth != width) {
		loadImage(background, width >= 1920 ? "/usr/share/enigma2/magicbox/assets/background-1920x1080.jpg" : "/usr/share/enigma2/magicbox/assets/background.jpg", 0, 0, 0);
		if (background) getDesktop(0)->makeCompatiblePixmap(*background);
		backgroundWidth = width;
	}
	return background;
}
void releaseMagicBoxBackground() {
	cachedBackground() = nullptr;
}
eMagicBoxFrame::eMagicBoxFrame(eWidget *parent): eWidget(parent) { setTransparent(0); }
void eMagicBoxFrame::setText(const std::string& text) { if (m_text != text) { m_text = text; invalidate(); } }
void eMagicBoxFrame::setKeys(const std::string& red, const std::string& green, const std::string& yellow, const std::string& blue) {
	const std::string keys[] = {red, green, yellow, blue}; bool changed = false;
	for (int i = 0; i < 4; ++i) if (m_keys[i] != keys[i]) { m_keys[i] = keys[i]; changed = true; }
	if (changed) invalidate();
}
int eMagicBoxFrame::event(int ev, void* data, void* data2) {
	if (ev != evtPaint) return eWidget::event(ev, data, data2);
	auto& p = *static_cast<gPainter*>(data2); int w = size().width();
	const MagicBoxDrawing::Layout layout(size());
	auto box = [&](int x, int y, int a, int b) { return layout.box(x, y, a, b); };
	auto fill = [&](int x, int y, int a, int b, unsigned color) { p.setForegroundColor(gRGB(color)); p.fill(box(x,y,a,b)); };
	ePtr<gFont> font = layout.font(24), small = layout.font(18);
	auto text = [&](int x, int y, int a, int b, const std::string& value, unsigned color, bool tiny = false, bool center = false) { p.setForegroundColor(gRGB(color)); p.setFont(tiny ? small : font); p.renderText(box(x,y,a,b), value, gPainter::RT_VALIGN_CENTER | gPainter::RT_ELLIPSIS | gPainter::RT_BLEND | (center ? gPainter::RT_HALIGN_CENTER : 0)); };
	if (layout.scart) {
		p.setForegroundColor(gRGB(0x090f18));
		p.fill(eRect(ePoint(0, 0), size()));
		MagicBoxDrawing::scartHeader(p, layout, 4);
	} else {
		if (auto background = magicBoxBackground(w)) p.blit(background, ePoint(0,0)); else fill(0,0,1280,720,0x000718);
		fill(30,125,1220,46,0x06132f);
		for (const auto& tab : MagicBoxDrawing::tabs) {
			if (tab.id == 4) MagicBoxDrawing::selectedTab(p, tab, layout);
			text(tab.x,126,tab.width,44,tab.label,tab.id == 4 ? 0xedf6ff : 0xabc9dc,false,true);
		}
	}
	text(40,178,1200,31,m_text,0xb9d9ed); fill(38,214,1208,432,0x2bc9ed); fill(40,216,1204,428,0x07142f);
	fill(0,663,1280,2,0x32dcff); fill(0,665,1280,55,0x06162e);
	text(39,675,1100,31,"OK  Seç     EXIT  Geri     MENU  Settings",0xabc9dc,true);
	const unsigned colors[] = {0xec4057,0x47db7e,0xffd641,0x3eb4ff};
	for (int i=0;i<4;++i) text(42+i*295,611,280,29,m_keys[i].empty() ? "" : "●  "+m_keys[i],colors[i],true);
	return 0;
}
