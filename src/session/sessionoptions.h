// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include <vector>

namespace kfenetre
{

/// Command line of kfenetre-session. Pure: parsed from a string list so it is testable anywhere.
struct SessionOptions {
    enum class Mode {
        Companion, ///< Explorer's taskbar stays as it is.
        Hide, ///< Explorer keeps running, its taskbar is hidden (KFENETRE_MODE=replace for Plasma).
    };

    Mode mode = Mode::Companion;
    std::string launcher; ///< launch-plasmashell.cmd; empty = discover next to the executable
    std::size_t maxCrashes = 3;
    int windowSeconds = 30;
    bool help = false;
    std::string error; ///< non-empty when the arguments were invalid

    static SessionOptions parse(const std::vector<std::string> &args);
};

} // namespace kfenetre
