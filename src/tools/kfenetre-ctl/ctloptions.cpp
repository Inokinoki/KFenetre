// SPDX-License-Identifier: GPL-2.0-or-later
#include "ctloptions.h"

namespace kfenetre
{

CtlCommand CtlCommand::parse(const std::vector<std::string> &args)
{
    CtlCommand c;
    if (args.empty()) {
        c.verb = Verb::Help;
        return c;
    }
    const std::string &v = args[0];
    if (v == "status") {
        c.verb = Verb::Status;
    } else if (v == "start") {
        c.verb = Verb::Start;
    } else if (v == "stop") {
        c.verb = Verb::Stop;
    } else if (v == "restore") {
        c.verb = Verb::Restore;
    } else if (v == "dump") {
        c.verb = Verb::Dump;
    } else if (v == "help" || v == "--help" || v == "-h" || v == "/?") {
        c.verb = Verb::Help;
        return c;
    } else {
        c.error = "unknown command '" + v + "'";
        return c;
    }

    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::string &a = args[i];
        if (a == "--mode" && c.verb == Verb::Start) {
            if (i + 1 >= args.size()) {
                c.error = "missing value for --mode";
                return c;
            }
            c.mode = args[++i];
            if (c.mode != "companion" && c.mode != "hide") {
                c.error = "unknown mode '" + c.mode + "' (companion|hide)";
                return c;
            }
        } else if (a == "--out" && c.verb == Verb::Dump) {
            if (i + 1 >= args.size()) {
                c.error = "missing value for --out";
                return c;
            }
            c.out = args[++i];
        } else {
            c.error = "unexpected argument '" + a + "' for '" + v + "'";
            return c;
        }
    }
    return c;
}

} // namespace kfenetre
