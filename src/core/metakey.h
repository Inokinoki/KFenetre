// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace kfenetre
{

/// Recognises "the Windows key was tapped on its own" from a stream of key events, the gesture that opens the
/// Start menu on Windows and the application launcher on Plasma (shortcut "Meta"). Pure state machine: the
/// keyboard hook feeds it every real (non-injected) key event.
class MetaKeyTracker
{
public:
    enum class Key {
        Other,
        LeftMeta,
        RightMeta,
    };
    enum class Action {
        None,
        Tap, ///< the Win key was released and nothing else was pressed while it was down
    };

    /// `down`: press (auto-repeat included) or release.
    Action onKey(Key key, bool down)
    {
        if (key == Key::Other) {
            if (down && held_ != 0) {
                clean_ = false; // Win+E, Win+1...: a combination, not a tap
            }
            return Action::None;
        }
        const int bit = key == Key::LeftMeta ? 1 : 2;
        if (down) {
            if (held_ == 0) {
                clean_ = true;
            }
            if (held_ != 0 && (held_ & bit) == 0) {
                clean_ = false; // second Win key while the first is down
            }
            held_ |= bit; // auto-repeat sets the same bit again
            return Action::None;
        }
        const bool tap = held_ == bit && clean_;
        held_ &= ~bit;
        if (held_ == 0) {
            clean_ = false;
        }
        return tap ? Action::Tap : Action::None;
    }

    bool metaHeld() const
    {
        return held_ != 0;
    }

private:
    int held_ = 0; // bit 0 left Win, bit 1 right Win
    bool clean_ = false;
};

} // namespace kfenetre
