// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <string>

namespace kfenetre::appsync
{

constexpr int kDefaultRescanMinutes = 10;
constexpr int kMaxRescanMinutes = 24 * 60;

/// Parses a rescan interval in minutes. Accepts only plain non-negative integers. 0 stays 0 (timer disabled), other
/// values are clamped to [1, kMaxRescanMinutes]. Returns false (and leaves `minutes` alone) for anything else.
bool parseRescanMinutes(const std::string &text, int &minutes);

/// Decides when kfenetre-appsync --watch rescans. Pure: the caller supplies a monotonic clock in milliseconds.
///  - a change notification starts (or extends) a quiet period, `debounceMs`: installers write many files and the
///    scan only runs once things settle;
///  - a burst that never settles is still scanned after `maxWaitMs`;
///  - `rescanIntervalMs` > 0 adds a safety-net rescan that long after the last scan, whatever happened in between.
class WatchScheduler
{
public:
    WatchScheduler(std::int64_t debounceMs, std::int64_t maxWaitMs, std::int64_t rescanIntervalMs);

    /// Something may have changed (file event, registry event, buffer overflow...).
    void notifyChange(std::int64_t now);
    /// A scan has just finished (also call it for the initial scan).
    void markScanned(std::int64_t now);

    bool due(std::int64_t now) const;
    /// Milliseconds until due() becomes true; 0 when already due; -1 when nothing is scheduled (wait forever).
    std::int64_t msUntilDue(std::int64_t now) const;

private:
    std::int64_t dueAt(bool &scheduled) const;

    std::int64_t debounceMs_;
    std::int64_t maxWaitMs_;
    std::int64_t rescanIntervalMs_;
    bool pending_ = false;
    std::int64_t firstEvent_ = 0;
    std::int64_t lastEvent_ = 0;
    std::int64_t lastScan_ = 0;
};

} // namespace kfenetre::appsync
