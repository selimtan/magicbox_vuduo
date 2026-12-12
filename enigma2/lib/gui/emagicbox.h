/* Magic Box is a built-in Enigma2 widget, not a PluginDescriptor. */
#ifndef ENIGMA_GUI_EMAGICBOX_H
#define ENIGMA_GUI_EMAGICBOX_H
#include <lib/gui/ewidget.h>
#include <libsig_comp.h>

class eMagicBoxHome: public eWidget, public sigc::trackable
{
public:
	eMagicBoxHome(eWidget *parent);
	~eMagicBoxHome();
	void setActive(bool active);
	void layoutChanged();
	void setTab(int tab);
	int getTab() const;
	void setFullscreen(bool fullscreen);
	void setPlaybackState(bool available, const std::string &message);
	void setRadioStation(const std::string &name);
	std::string getRadioStationId() const;
	void recordRadioPlay(const std::string &stationId);
	void setGamePreviewVisible(bool visible);
	bool gamePreviewVisible() const;
	void setGamePreviewFrame(const ePtr<gPixmap> &frame, const eRect &rect = {});
	bool gamePreviewHeld() const;
	void restoreServiceSelection(const std::string& reference);
	void reloadAccount();
	void cancelAccount();
	void reloadTV();
	void setSettings(const std::string &rows);
	void showMessage(const std::string &message);
	std::string getService() const;
	std::string getGameVideo() const;
	std::string getGameSnap() const;
	std::string getName() const;
	std::string getFrontPanelName() const;
	std::string getGroup() const;
	int getSelection() const;
	std::string getMetrics() const;
	void saveAccount(const std::string &url, const std::string &username, const std::string &password);
	void saveNostaljiAccount(const std::string &url, const std::string &username, const std::string &password);
	int handleAction(int action);
	void enterDigit(unsigned digit);
	// 0 preview, 1 full screen, 2 Settings root, 3 account form, 4 Settings item,
	// 5 full screen -> home, 6 account saved, 7 sanitized account error,
	// 8 page changed (update native video window visibility), 9 native file playback,
	// 10 cancel automatic preview immediately after selection/navigation changes.
	// 11 Nostalji account form, 12 Nostalji account saved, 13 account error.
	// 14 tab changed (invalidate pending explicit playback approvals).
	// 15 native arcade game launch.
	// 16 Games settings, 17 preview for the selected game.
	sigc::signal<void(int)> requested;
	std::string getMessage() const;
	enum MagicBoxHomeActions {
		moveUp, moveDown, pageUp, pageDown, previousTab, nextTab,
		select, back, settings, favorite, refresh, radioProvinces
	};
protected:
	int event(int event, void *data = 0, void *data2 = 0);
private:
	struct State;
	State *m;
	void receive(const int &);
	void preview();
	void prepareIcons();
	void loadIcon();
	void paint(gPainter &painter, const gRegion &region);
	void paintScart(gPainter &painter, const gRegion &region);
	void finishPaint();
	void reportMetrics(int what);
	void navigate(int amount);
	void moveTo(int position, int first = -1);
	void jumpToNumber();
	void clearDigits();
	void open(const std::string &key, bool force = false);
	void selected();
	void redraw(bool full = false, int previous = -1);
};
#endif
