/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_GAME_H
#define ENIGMA_MAGICBOX_GAME_H
#include <lib/gui/ewidget.h>
#include <lib/base/ebase.h>
#include <lib/gdi/gmaindc.h>
#include <lib/magicbox/gameprotocol.h>
#include <array>
#include <chrono>
#include <string>
#include <sys/types.h>
#include <sched.h>
#include <vector>
class eMagicBoxGame : public eWidget, public sigc::trackable {
public:
    explicit eMagicBoxGame(eWidget *parent);
    ~eMagicBoxGame();
    void start(const std::string &core, const std::string &rom, const std::string &save,
        bool scanlines, bool showFps, bool showInputLag, bool scart, bool autoScartTiming, bool scart240p);
    void stop();
    bool active() const { return m_pid > 0 || m_displayOwned; }
    bool key(int code, int flags);
    void input(unsigned buttons, unsigned durationMs);
    std::string metrics() const;
    void benchmark(bool enabled) { m_benchmark = enabled; }
    void renderer(int mode);
    sigc::signal<void(const std::string &)> closed;
protected:
    int event(int event, void *data = nullptr, void *data2 = nullptr) override;
private:
    using Clock = std::chrono::steady_clock;
    ePtr<eTimer> m_timer;
    ePtr<gMainDC> m_display;
    gUnmanagedSurface *m_lease = nullptr;
    MagicBoxGame::Shared *m_shared = nullptr;
    int m_fd = -1, m_presenter = -1;
    bool m_displayOwned = false, m_restoreFailed = false, m_scartTimingPending = false;
    bool m_scart240p = false, m_autoScartTiming = false;
    bool m_measureInputLag = false;
    pid_t m_pid = -1;
    std::string m_directory, m_core, m_name, m_exitError, m_restoreScartMode;
    std::array<Clock::time_point, 16> m_expiry{};
    Clock::time_point m_stopping{}, m_started{};
    bool m_benchmark = false;
    void tick();
    bool cleanup();
    bool changeScartMode(const char *mode);
    void resolveScartTiming();
    void cancelScartTiming();
    bool ownedChild() const;
    struct ThreadPolicy { pid_t tid; cpu_set_t cpus; int nice; };
    std::vector<ThreadPolicy> m_uiScheduling;
    void lowerUIScheduling();
    bool restoreUIScheduling();
};
#endif
