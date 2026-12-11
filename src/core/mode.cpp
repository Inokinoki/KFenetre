// SPDX-License-Identifier: GPL-2.0-or-later
#include "mode.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace kfenetre
{

Mode parseMode(const std::string &value)
{
    std::string v = value;
    std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return v == "replace" ? Mode::Replace : Mode::Companion;
}

const char *modeName(Mode mode)
{
    return mode == Mode::Replace ? "replace" : "companion";
}

Mode currentMode()
{
#ifdef _WIN32
    char *buf = nullptr;
    std::size_t len = 0;
    std::string value;
    if (_dupenv_s(&buf, &len, "KFENETRE_MODE") == 0 && buf) {
        value = buf;
        std::free(buf);
    }
    return parseMode(value);
#else
    const char *env = std::getenv("KFENETRE_MODE");
    return parseMode(env ? env : "");
#endif
}

} // namespace kfenetre
