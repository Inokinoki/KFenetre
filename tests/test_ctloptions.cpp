// SPDX-License-Identifier: GPL-2.0-or-later
#include "check.h"
#include "ctloptions.h"

using kfenetre::CtlCommand;
using Verb = CtlCommand::Verb;

int main()
{
    CHECK(CtlCommand::parse({}).verb == Verb::Help);
    CHECK(CtlCommand::parse({"help"}).verb == Verb::Help);
    CHECK(CtlCommand::parse({"status"}).verb == Verb::Status);
    CHECK(CtlCommand::parse({"stop"}).verb == Verb::Stop);
    CHECK(CtlCommand::parse({"restore"}).verb == Verb::Restore);
    {
        const auto c = CtlCommand::parse({"start"});
        CHECK(c.verb == Verb::Start && c.error.empty() && c.mode == "companion");
    }
    {
        const auto c = CtlCommand::parse({"start", "--mode", "hide"});
        CHECK(c.verb == Verb::Start && c.error.empty() && c.mode == "hide");
    }
    {
        const auto c = CtlCommand::parse({"dump", "--out", "report.txt"});
        CHECK(c.verb == Verb::Dump && c.error.empty() && c.out == "report.txt");
    }
    CHECK(!CtlCommand::parse({"start", "--mode", "replace"}).error.empty());
    CHECK(!CtlCommand::parse({"start", "--mode"}).error.empty());
    CHECK(!CtlCommand::parse({"status", "--mode", "hide"}).error.empty()); // --mode is only for start
    CHECK(!CtlCommand::parse({"dump", "--mode", "hide"}).error.empty());
    CHECK(!CtlCommand::parse({"frobnicate"}).error.empty());
    return kfResult();
}
