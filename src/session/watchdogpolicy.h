// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <deque>

namespace kfenetre
{

/// Pure crash-loop policy for the session watchdog: no clocks, no processes.
/// The caller feeds in timestamps, so it is fully unit-testable on any OS.
///
/// Contract: `maxCrashes` crashes within `window` => FallbackToExplorer
/// (start explorer.exe and restore its taskbar); otherwise Restart.
class WatchdogPolicy
{
public:
    using Clock = std::chrono::steady_clock;

    enum class Action {
        Restart,
        FallbackToExplorer,
    };

    explicit WatchdogPolicy(std::size_t maxCrashes = 3, std::chrono::milliseconds window = std::chrono::seconds(30));

    /// Records a crash at `now` and returns what the watchdog should do.
    /// Once FallbackToExplorer has been returned, it keeps being returned until reset().
    Action onCrash(Clock::time_point now);

    /// Number of crashes currently inside the window (as of the last onCrash).
    std::size_t recentCrashes() const
    {
        return m_crashes.size();
    }

    bool inFallback() const
    {
        return m_fallback;
    }

    /// Clears history, e.g. after the user explicitly switches mode back.
    void reset();

private:
    std::size_t m_maxCrashes;
    std::chrono::milliseconds m_window;
    std::deque<Clock::time_point> m_crashes;
    bool m_fallback = false;
};

} // namespace kfenetre
