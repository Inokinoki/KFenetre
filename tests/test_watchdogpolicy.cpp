// SPDX-License-Identifier: GPL-2.0-or-later
#include "check.h"
#include "watchdogpolicy.h"

using namespace kfenetre;
using std::chrono::seconds;
using Action = WatchdogPolicy::Action;

static WatchdogPolicy::Clock::time_point t(int s)
{
    return WatchdogPolicy::Clock::time_point(seconds(s));
}

int main()
{
    {
        // Three crashes inside the window => fallback on the third.
        WatchdogPolicy p(3, seconds(30));
        CHECK(p.onCrash(t(100)) == Action::Restart);
        CHECK(p.onCrash(t(105)) == Action::Restart);
        CHECK(p.onCrash(t(110)) == Action::FallbackToExplorer);
        CHECK(p.inFallback());
    }
    {
        // Spread-out crashes never trigger fallback.
        WatchdogPolicy p(3, seconds(30));
        CHECK(p.onCrash(t(0)) == Action::Restart);
        CHECK(p.onCrash(t(31)) == Action::Restart);
        CHECK(p.onCrash(t(62)) == Action::Restart);
        CHECK(p.onCrash(t(93)) == Action::Restart);
        CHECK(p.recentCrashes() == 1);
        CHECK(!p.inFallback());
    }
    {
        // Boundary: a crash exactly `window` old still counts.
        WatchdogPolicy p(2, seconds(30));
        CHECK(p.onCrash(t(0)) == Action::Restart);
        CHECK(p.onCrash(t(30)) == Action::FallbackToExplorer);
    }
    {
        // Fallback is sticky until reset.
        WatchdogPolicy p(2, seconds(10));
        p.onCrash(t(0));
        CHECK(p.onCrash(t(1)) == Action::FallbackToExplorer);
        CHECK(p.onCrash(t(1000)) == Action::FallbackToExplorer);
        p.reset();
        CHECK(!p.inFallback());
        CHECK(p.recentCrashes() == 0);
        CHECK(p.onCrash(t(2000)) == Action::Restart);
    }
    {
        // maxCrashes == 0 is clamped to 1: first crash falls back.
        WatchdogPolicy p(0, seconds(10));
        CHECK(p.onCrash(t(0)) == Action::FallbackToExplorer);
    }
    return kfResult();
}
