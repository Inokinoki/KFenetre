// SPDX-License-Identifier: GPL-2.0-or-later
#include "check.h"
#include "sessionoptions.h"

using kfenetre::SessionOptions;

int main()
{
    {
        const auto o = SessionOptions::parse({});
        CHECK(o.error.empty());
        CHECK(o.mode == SessionOptions::Mode::Companion);
        CHECK(o.maxCrashes == 3);
        CHECK(o.windowSeconds == 30);
    }
    {
        const auto o = SessionOptions::parse({"--mode", "hide", "--launcher", "C:/x/launch.cmd", "--max-crashes", "5", "--window", "60"});
        CHECK(o.error.empty());
        CHECK(o.mode == SessionOptions::Mode::Hide);
        CHECK(o.launcher == "C:/x/launch.cmd");
        CHECK(o.maxCrashes == 5);
        CHECK(o.windowSeconds == 60);
    }
    CHECK(SessionOptions::parse({"--help"}).help);
    CHECK(!SessionOptions::parse({"--mode", "replace"}).error.empty());
    CHECK(!SessionOptions::parse({"--mode"}).error.empty());
    CHECK(!SessionOptions::parse({"--max-crashes", "0"}).error.empty());
    CHECK(!SessionOptions::parse({"--max-crashes", "abc"}).error.empty());
    CHECK(!SessionOptions::parse({"--bogus"}).error.empty());
    return kfResult();
}
