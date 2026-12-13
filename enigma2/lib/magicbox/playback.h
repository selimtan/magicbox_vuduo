/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_PLAYBACK_H
#define ENIGMA_MAGICBOX_PLAYBACK_H
#include <cstdint>
#include <optional>
#include <string>

namespace MagicBox
{

// Native approval state. A modal losing focus never cancels an explicit user
// request; changing tabs always does, including leaving and returning to it.
class PlaybackApproval
{
  public:
	enum class Step
	{
		None,
		BlockedPreview,
		Pin,
		Timeshift,
		Play
	};
	struct Request
	{
		std::string reference;
		bool fullscreen = false;
		bool preview = false;
		int tab = 0;
		std::uint64_t token = 0;
		std::string radioStationId;
	};
	Step request(std::string reference, bool fullscreen, bool preview, bool protectedService, bool timeshift,
				 std::string radioStationId = {});
	Step answer(std::uint64_t token, bool accepted, bool timeshift);
	void tabChanged(int tab);
	void cancel();
	std::optional<Request> ready(std::uint64_t token) const;
	std::uint64_t token() const
	{
		return m_sequence;
	}
	Step step() const
	{
		return m_step;
	}

  private:
	int m_tab = 0;
	std::uint64_t m_sequence = 0;
	std::optional<Request> m_pending;
	Step m_step = Step::None;
};

} // namespace MagicBox
#endif
