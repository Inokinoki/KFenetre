// SPDX-License-Identifier: GPL-2.0-or-later
#include "check.h"
#include "mode.h"

using namespace kfenetre;

int main()
{
    CHECK(parseMode("replace") == Mode::Replace);
    CHECK(parseMode("REPLACE") == Mode::Replace);
    CHECK(parseMode("companion") == Mode::Companion);
    CHECK(parseMode("") == Mode::Companion);
    CHECK(parseMode("garbage") == Mode::Companion);
    CHECK(std::string(modeName(Mode::Replace)) == "replace");
    CHECK(std::string(modeName(Mode::Companion)) == "companion");
    return kfResult();
}
