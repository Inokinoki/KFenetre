// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>

namespace kfenetre
{

struct WindowsVersion {
    std::uint32_t major = 0;
    std::uint32_t minor = 0;
    std::uint32_t build = 0;

    bool isValid() const
    {
        return major != 0;
    }
};

/// Windows 11 starts at build 22000.
bool isWindows11(const WindowsVersion &v);

/// Build-number dispatch helper for private-api: true if build lies in [first, last].
bool buildInRange(const WindowsVersion &v, std::uint32_t first, std::uint32_t last);

/// Detects the running OS version. On non-Windows hosts returns an invalid (zeroed) version.
/// Uses RtlGetVersion on Windows (GetVersionEx lies without a manifest).
WindowsVersion detectWindowsVersion();

} // namespace kfenetre
