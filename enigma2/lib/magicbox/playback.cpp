/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <lib/magicbox/playback.h>
#include <utility>

namespace MagicBox
{
PlaybackApproval::Step PlaybackApproval::request(std::string reference, bool fullscreen, bool preview,
												 bool protectedService, bool timeshift, std::string radioStationId)
{
	cancel();
	if (reference.empty())
		return Step::None;
	if (preview && (protectedService || timeshift))
		return m_step = Step::BlockedPreview;
	m_pending = Request{std::move(reference), fullscreen, preview, m_tab, m_sequence, std::move(radioStationId)};
	return m_step = protectedService ? Step::Pin : timeshift ? Step::Timeshift : Step::Play;
}
PlaybackApproval::Step PlaybackApproval::answer(std::uint64_t token, bool accepted, bool timeshift)
{
	if (!m_pending || token != m_sequence || m_pending->tab != m_tab ||
		(m_step != Step::Pin && m_step != Step::Timeshift))
		return Step::None;
	if (!accepted)
	{
		cancel();
		return Step::None;
	}
	return m_step = m_step == Step::Pin && timeshift ? Step::Timeshift : Step::Play;
}
void PlaybackApproval::tabChanged(int tab)
{
	if (m_tab != tab)
	{
		m_tab = tab;
		cancel();
	}
}
void PlaybackApproval::cancel()
{
	++m_sequence;
	m_pending.reset();
	m_step = Step::None;
}
std::optional<PlaybackApproval::Request> PlaybackApproval::ready(std::uint64_t token) const
{
	return token == m_sequence && m_step == Step::Play && m_pending && m_pending->tab == m_tab ? m_pending
																							   : std::nullopt;
}
} // namespace MagicBox
