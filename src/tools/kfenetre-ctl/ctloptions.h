// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include <vector>

namespace kfenetre
{

/// kfenetre-ctl command line. Pure (no OS calls) so it can be unit-tested anywhere.
struct CtlCommand {
    enum class Verb {
        None,
        Status,
        Start,
        Stop,
        Restore,
        Dump,
        Help,
    };

    Verb verb = Verb::None;
    std::string mode = "companion"; ///< start: companion | hide
    std::string out; ///< dump: write the report to this file instead of stdout
    std::string error;

    static CtlCommand parse(const std::vector<std::string> &args);
};

} // namespace kfenetre
