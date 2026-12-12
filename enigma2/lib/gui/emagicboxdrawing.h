/* Internal drawing helpers; no additional Python/SWIG interface. */
#ifndef ENIGMA_GUI_EMAGICBOXDRAWING_H
#define ENIGMA_GUI_EMAGICBOXDRAWING_H
#include <lib/gdi/erect.h>
#include <algorithm>
#include <cstdint>
#include <array>
#include <string>

class gPixmap;
class gPainter;
class gFont;

namespace MagicBoxDrawing {
// Public IDs stay stable; visual order is independent of their numbers.
struct Tab { int id; const char *label; int x, width; };
inline constexpr int RadioTab = 7;
inline constexpr std::array<Tab, 8> tabs{{
	{0, "TV", 30, 150}, {1, "IPTV", 180, 150},
	{5, "NOSTALJİ TV", 330, 170}, {RadioTab, "RADYO", 500, 150},
	{2, "MEDYA", 650, 150}, {6, "GAMES", 800, 150},
	{3, "FAVORITES", 950, 150}, {4, "SETTINGS", 1100, 150}
}};
inline int adjacentTab(int current, int direction) {
	for (size_t i = 0; i < tabs.size(); ++i) if (tabs[i].id == current)
		return tabs[(i + tabs.size() + direction) % tabs.size()].id;
	return 0;
}

inline bool isScartMode(const std::string &mode) {
	return mode == "pal" || mode == "ntsc";
}
bool scartLayout();
void setScartLayout(bool enabled);
struct Layout {
	explicit Layout(const eSize &size)
		: scart(scartLayout()), canvas(size),
		  insetX(scart ? size.width() * 48 / 1280 : 0),
		  insetY(scart ? size.height() * 36 / 720 : 0) {}
	eRect box(int x, int y, int width, int height) const {
		const int w = canvas.width() - 2 * insetX, h = canvas.height() - 2 * insetY;
		return eRect(insetX + x * w / 1280, insetY + y * h / 720, width * w / 1280, height * h / 720);
	}
	// A 768x576 square-pixel grid describes the displayed 4:3 picture.
	eRect scartBox(int x, int y, int width, int height) const {
		return eRect(x * canvas.width() / 768, y * canvas.height() / 576,
			width * canvas.width() / 768, height * canvas.height() / 576);
	}
	eRect preview() const { return scart ? scartBox(516, 368, 214, 136) : box(603, 193, 640, 362); }
	int scartRowY(int row, bool radio) const { return radio ? 110 + row * 37 : 112 + row * 29; }
	int scartRowHeight(bool radio) const { return radio ? 36 : 28; }
	eRect rowBounds(int row, bool radio) const {
		return scart ? scartBox(36, scartRowY(row, radio), 696, scartRowHeight(radio)) : box(38, 194 + row * 52, 533, 51);
	}
	eRect icon(int row, bool radio = false) const {
		if (radio) return scart ? scartBox(49, scartRowY(row, true) + 3, 34, 30) : box(52, 198 + row * 52, 43, 42);
		return scart ? scartBox(44, scartRowY(row, false) + 3, 60, 24) : box(50, 198 + row * 52, 66, 42);
	}
	eRect infoBar() const { return scart ? scartBox(36, 460, 696, 83) : box(38, 604, 1204, 92); }
	gFont *font(int points, bool symbol = false) const;
	gFont *scartFont(int pixels) const;
	const bool scart;
	const eSize canvas;
	const int insetX, insetY;
};
// Integrate the source pixel footprint, weighting RGB by alpha to avoid halos.
// Input/output use the native BGRA surface layout with ordinary opacity alpha.
inline void resizeArea(const uint8_t *src, int iw, int ih, int istride,
	uint8_t *dst, int ow, int oh, int ostride)
{
	const uint64_t total = uint64_t(iw) * ih;
	for (int y = 0; y < oh; ++y) {
		const int top = y * ih, bottom = (y + 1) * ih;
		for (int x = 0; x < ow; ++x) {
			const int left = x * iw, right = (x + 1) * iw;
			uint64_t alpha = 0, color[3] = {};
			for (int sy = top / oh; sy < (bottom + oh - 1) / oh; ++sy) {
				const int wy = std::min(bottom, (sy + 1) * oh) - std::max(top, sy * oh);
				for (int sx = left / ow; sx < (right + ow - 1) / ow; ++sx) {
					const int wx = std::min(right, (sx + 1) * ow) - std::max(left, sx * ow);
					const uint8_t *pixel = src + sy * istride + sx * 4;
					const uint64_t weight = uint64_t(wx) * wy * pixel[3];
					alpha += weight;
					for (int c = 0; c < 3; ++c) color[c] += weight * pixel[c];
				}
			}
			uint8_t *pixel = dst + y * ostride + x * 4;
			for (int c = 0; c < 3; ++c) pixel[c] = alpha ? (color[c] + alpha / 2) / alpha : 0;
			pixel[3] = (alpha + total / 2) / total;
		}
	}
}

gPixmap *smoothPixmap(gPixmap *source, const eSize &target);
void selectedTab(gPainter &painter, const Tab &tab, const Layout &layout);
void scartHeader(gPainter &painter, const Layout &layout, int activeTab);
}
#endif
