// SPDX-License-Identifier: GPL-2.0-or-later
#include "check.h"
#include "windowsbuild.h"

using namespace kfenetre;

int main()
{
    CHECK(isWindows11({10, 0, 22000}));
    CHECK(isWindows11({10, 0, 26200}));
    CHECK(!isWindows11({10, 0, 19045}));

    CHECK(buildInRange({10, 0, 22621}, 22000, 22630));
    CHECK(!buildInRange({10, 0, 26100}, 22000, 22630));
    CHECK(!buildInRange({}, 0, 100000)); // invalid version never matches

#ifdef _WIN32
    CHECK(detectWindowsVersion().isValid());
#else
    CHECK(!detectWindowsVersion().isValid());
#endif
    return kfResult();
}
