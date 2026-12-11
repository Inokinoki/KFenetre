// SPDX-License-Identifier: GPL-2.0-or-later
#include "windowsbuild.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace kfenetre
{

bool isWindows11(const WindowsVersion &v)
{
    return v.major > 10 || (v.major == 10 && v.build >= 22000);
}

bool buildInRange(const WindowsVersion &v, std::uint32_t first, std::uint32_t last)
{
    return v.isValid() && v.build >= first && v.build <= last;
}

WindowsVersion detectWindowsVersion()
{
#ifdef _WIN32
    using RtlGetVersionFn = LONG(WINAPI *)(OSVERSIONINFOW *);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) {
        return {};
    }
    auto fn = reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void *>(GetProcAddress(ntdll, "RtlGetVersion")));
    if (!fn) {
        return {};
    }
    OSVERSIONINFOW info{};
    info.dwOSVersionInfoSize = sizeof(info);
    if (fn(&info) != 0) {
        return {};
    }
    return {info.dwMajorVersion, info.dwMinorVersion, info.dwBuildNumber};
#else
    return {};
#endif
}

} // namespace kfenetre
