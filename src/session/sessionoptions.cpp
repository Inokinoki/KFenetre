// SPDX-License-Identifier: GPL-2.0-or-later
#include "sessionoptions.h"

#include <cstdlib>

namespace kfenetre
{

SessionOptions SessionOptions::parse(const std::vector<std::string> &args)
{
    SessionOptions o;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string &a = args[i];
        auto value = [&]() -> const std::string * {
            if (i + 1 >= args.size()) {
                o.error = "missing value for " + a;
                return nullptr;
            }
            return &args[++i];
        };
        if (a == "--help" || a == "-h") {
            o.help = true;
        } else if (a == "--mode") {
            const std::string *v = value();
            if (!v) {
                break;
            }
            if (*v == "companion") {
                o.mode = Mode::Companion;
            } else if (*v == "hide") {
                o.mode = Mode::Hide;
            } else {
                o.error = "unknown mode '" + *v + "' (companion|hide)";
                break;
            }
        } else if (a == "--launcher") {
            const std::string *v = value();
            if (!v) {
                break;
            }
            o.launcher = *v;
        } else if (a == "--max-crashes" || a == "--window") {
            const std::string *v = value();
            if (!v) {
                break;
            }
            char *end = nullptr;
            const long n = std::strtol(v->c_str(), &end, 10);
            if (!end || *end != '\0' || n <= 0 || n > 100000) {
                o.error = "invalid number for " + a + ": '" + *v + "'";
                break;
            }
            if (a == "--max-crashes") {
                o.maxCrashes = static_cast<std::size_t>(n);
            } else {
                o.windowSeconds = static_cast<int>(n);
            }
        } else {
            o.error = "unknown argument '" + a + "'";
            break;
        }
    }
    return o;
}

} // namespace kfenetre
