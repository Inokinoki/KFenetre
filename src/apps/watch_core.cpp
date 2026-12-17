// SPDX-License-Identifier: GPL-2.0-or-later
#include "watch_core.h"

#include <algorithm>

namespace kfenetre::appsync
{

bool parseRescanMinutes(const std::string &text, int &minutes)
{
    if (text.empty() || text.size() > 6) {
        return false;
    }
    long v = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        v = v * 10 + (c - '0');
    }
    minutes = v == 0 ? 0 : static_cast<int>(std::clamp<long>(v, 1, kMaxRescanMinutes));
    return true;
}

WatchScheduler::WatchScheduler(std::int64_t debounceMs, std::int64_t maxWaitMs, std::int64_t rescanIntervalMs)
    : debounceMs_(debounceMs)
    , maxWaitMs_(maxWaitMs)
    , rescanIntervalMs_(rescanIntervalMs)
{
}

void WatchScheduler::notifyChange(std::int64_t now)
{
    if (!pending_) {
        pending_ = true;
        firstEvent_ = now;
    }
    lastEvent_ = now;
}

void WatchScheduler::markScanned(std::int64_t now)
{
    pending_ = false;
    lastScan_ = now;
}

std::int64_t WatchScheduler::dueAt(bool &scheduled) const
{
    scheduled = false;
    std::int64_t at = 0;
    if (pending_) {
        at = std::min(lastEvent_ + debounceMs_, firstEvent_ + maxWaitMs_);
        scheduled = true;
    }
    if (rescanIntervalMs_ > 0) {
        const std::int64_t t = lastScan_ + rescanIntervalMs_;
        at = scheduled ? std::min(at, t) : t;
        scheduled = true;
    }
    return at;
}

bool WatchScheduler::due(std::int64_t now) const
{
    return msUntilDue(now) == 0;
}

std::int64_t WatchScheduler::msUntilDue(std::int64_t now) const
{
    bool scheduled = false;
    const std::int64_t at = dueAt(scheduled);
    return scheduled ? std::max<std::int64_t>(0, at - now) : -1;
}

} // namespace kfenetre::appsync
