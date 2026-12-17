// SPDX-License-Identifier: GPL-2.0-or-later
#include "check.h"
#include "watch_core.h"

using namespace kfenetre::appsync;

int main()
{
    int m = 123;
    CHECK(parseRescanMinutes("10", m) && m == 10);
    CHECK(parseRescanMinutes("0", m) && m == 0);
    CHECK(parseRescanMinutes("000", m) && m == 0);
    CHECK(parseRescanMinutes("99999", m) && m == kMaxRescanMinutes);
    m = 7;
    CHECK(!parseRescanMinutes("", m) && m == 7);
    CHECK(!parseRescanMinutes("-1", m) && m == 7);
    CHECK(!parseRescanMinutes("1.5", m) && m == 7);
    CHECK(!parseRescanMinutes("ten", m) && m == 7);
    CHECK(!parseRescanMinutes(" 5", m) && m == 7);
    CHECK(!parseRescanMinutes("1234567", m) && m == 7);

    // timer only: first scan at t=0, rescan every 10 minutes after the last scan
    {
        WatchScheduler s(2000, 30000, 600000);
        s.markScanned(0);
        CHECK(!s.due(599999));
        CHECK(s.msUntilDue(1000) == 599000);
        CHECK(s.due(600000));
        s.markScanned(600000);
        CHECK(!s.due(600001));
        CHECK(s.msUntilDue(600001) == 599999);
    }
    // events only (timer disabled): nothing is scheduled until a change arrives
    {
        WatchScheduler s(2000, 30000, 0);
        s.markScanned(0);
        CHECK(s.msUntilDue(5000000) == -1);
        CHECK(!s.due(5000000));
        s.notifyChange(100);
        CHECK(!s.due(2099));
        CHECK(s.due(2100));
        CHECK(s.msUntilDue(1100) == 1000);
        s.markScanned(2100);
        CHECK(s.msUntilDue(2100) == -1);
    }
    // debounce extends while the burst continues
    {
        WatchScheduler s(2000, 30000, 0);
        s.markScanned(0);
        s.notifyChange(1000);
        s.notifyChange(2500);
        s.notifyChange(4000);
        CHECK(!s.due(5999));
        CHECK(s.due(6000));
    }
    // a burst that never settles is scanned after maxWait
    {
        WatchScheduler s(2000, 10000, 0);
        s.markScanned(0);
        for (std::int64_t t = 1000; t <= 20000; t += 1000) {
            s.notifyChange(t);
        }
        CHECK(s.due(11000)); // first event at 1000 + 10000
        CHECK(s.msUntilDue(11000) == 0);
    }
    // an event shortly before the timer does not postpone the timer
    {
        WatchScheduler s(2000, 30000, 600000);
        s.markScanned(0);
        s.notifyChange(599500);
        CHECK(s.due(600000));
    }
    // overdue by a lot (suspend/resume) is simply due
    {
        WatchScheduler s(2000, 30000, 600000);
        s.markScanned(0);
        CHECK(s.due(86400000));
        CHECK(s.msUntilDue(86400000) == 0);
    }
    return kfResult();
}
