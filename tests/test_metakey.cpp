// SPDX-License-Identifier: GPL-2.0-or-later
#include "check.h"
#include "metakey.h"

using kfenetre::MetaKeyTracker;
using Key = MetaKeyTracker::Key;
using Action = MetaKeyTracker::Action;

int main()
{
    {   // a plain tap, with auto-repeat while it is held
        MetaKeyTracker t;
        CHECK(t.onKey(Key::LeftMeta, true) == Action::None);
        CHECK(t.metaHeld());
        CHECK(t.onKey(Key::LeftMeta, true) == Action::None);
        CHECK(t.onKey(Key::LeftMeta, true) == Action::None);
        CHECK(t.onKey(Key::LeftMeta, false) == Action::Tap);
        CHECK(!t.metaHeld());
    }
    {   // right Win works the same
        MetaKeyTracker t;
        t.onKey(Key::RightMeta, true);
        CHECK(t.onKey(Key::RightMeta, false) == Action::Tap);
    }
    {   // Win+E is a combination
        MetaKeyTracker t;
        t.onKey(Key::LeftMeta, true);
        CHECK(t.onKey(Key::Other, true) == Action::None);
        CHECK(t.onKey(Key::Other, false) == Action::None);
        CHECK(t.onKey(Key::LeftMeta, false) == Action::None);
        // and the next tap is clean again
        t.onKey(Key::LeftMeta, true);
        CHECK(t.onKey(Key::LeftMeta, false) == Action::Tap);
    }
    {   // a key pressed before Win and still held does not spoil a tap; its release is not a press
        MetaKeyTracker t;
        t.onKey(Key::Other, true);
        t.onKey(Key::LeftMeta, true);
        CHECK(t.onKey(Key::Other, false) == Action::None);
        CHECK(t.onKey(Key::LeftMeta, false) == Action::Tap);
    }
    {   // keys without Win held never produce anything
        MetaKeyTracker t;
        CHECK(t.onKey(Key::Other, true) == Action::None);
        CHECK(t.onKey(Key::Other, false) == Action::None);
        CHECK(t.onKey(Key::LeftMeta, false) == Action::None); // stray release
    }
    {   // both Win keys down: no tap from either release
        MetaKeyTracker t;
        t.onKey(Key::LeftMeta, true);
        t.onKey(Key::RightMeta, true);
        CHECK(t.onKey(Key::RightMeta, false) == Action::None);
        CHECK(t.onKey(Key::LeftMeta, false) == Action::None);
        CHECK(!t.metaHeld());
    }
    return kfResult();
}
