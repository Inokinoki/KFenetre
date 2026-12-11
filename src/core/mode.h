// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>

namespace kfenetre
{

/// Shell mode. Companion keeps Explorer running; Replace owns the Winlogon shell.
enum class Mode {
    Companion,
    Replace,
};

/// Parses the value of KFENETRE_MODE ("companion" / "replace", case-insensitive).
/// Anything else (including empty) yields Companion, the safe default.
Mode parseMode(const std::string &value);

const char *modeName(Mode mode);

/// Reads KFENETRE_MODE from the process environment.
Mode currentMode();

/// Full-replacement-only code paths must be gated on this.
inline bool isReplaceMode()
{
    return currentMode() == Mode::Replace;
}

} // namespace kfenetre
