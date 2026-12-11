// SPDX-License-Identifier: GPL-2.0-or-later
#include "watchdogpolicy.h"

namespace kfenetre
{

WatchdogPolicy::WatchdogPolicy(std::size_t maxCrashes, std::chrono::milliseconds window)
    : m_maxCrashes(maxCrashes == 0 ? 1 : maxCrashes)
    , m_window(window)
{
}

WatchdogPolicy::Action WatchdogPolicy::onCrash(Clock::time_point now)
{
    if (m_fallback) {
        return Action::FallbackToExplorer;
    }

    // Drop crashes that fell out of the window (age strictly greater than window).
    while (!m_crashes.empty() && now - m_crashes.front() > m_window) {
        m_crashes.pop_front();
    }
    m_crashes.push_back(now);

    if (m_crashes.size() >= m_maxCrashes) {
        m_fallback = true;
        return Action::FallbackToExplorer;
    }
    return Action::Restart;
}

void WatchdogPolicy::reset()
{
    m_crashes.clear();
    m_fallback = false;
}

} // namespace kfenetre
