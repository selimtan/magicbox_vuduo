/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_APPLICATION_H
#define ENIGMA_MAGICBOX_APPLICATION_H
#include <lib/gui/ewindow.h>
#include <libsig_comp.h>

namespace MagicBox
{
class Settings;
}

// Created directly by main(), with native input, navigation and forms.
// No Python Screen, GUIComponent, session or callback creates/drives this app.
class eMagicBoxApplication : public eWindow, public sigc::trackable
{
  public:
	eMagicBoxApplication(eWidgetDesktop *desktop, MagicBox::Settings &settings);
	~eMagicBoxApplication();
	void start();
	bool key(int code, int flags);
	static eMagicBoxApplication *getInstance();

  private:
	struct State;
	State *m;
	void requested(int action);
	void serviceEvent(int event);
	void refreshVideo();
	void refreshFrontPanel();
	void writeFrontPanel();
	eRect videoRect(const eSize &picture = {}) const;
	void positionVideo(const eSize &picture = {});
	void updateDisplayLayout();
	void fullscreen(bool enabled);
	void cancelPreview();
	void requestGamePreview();
	void stopGamePreviewMotion();
	void updateGamePreviewMotion();
	void startGamePreview();
	void loopGamePreview();
	void requestPlayback(bool full, bool preview);
	void approval();
	void playApproved();
	void account(bool nostalji);
	void rootSettings();
	void openSettings(int index);
	void settingsPage(int index);
	void parental();
	void closePanel();
	void media(const std::string &path);
	void game(const std::string &core, const std::string &path);
	void gamesSettings();
	void gamepadSettings(bool fromGames = false);
	void gamepadTick();
	void playPlaylist(size_t index);
	void updateMedia();
	void checkpointMedia();
	void stopMedia();
	void tkgs();
	void tkgsOptions();
	void configureTuners();
	void audioVideo();
	void showInformation();
	void power();
	void standby(bool enabled);
	void recordings();
	void network();
	bool dispatchKey(int code, int flags);
	void updates(bool refresh = false);
	void imageTools();
	void imageCatalog();
	void chooseDisk(std::function<void(std::string)> selected);
	void backup(bool restore = false);
	void backupPassword(const std::string &path, bool restore);
	void commonInterface(int slot = -1);
	void audioTracks();
	void subtitles();
};
#endif
