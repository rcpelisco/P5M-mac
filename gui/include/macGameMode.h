// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace p5m {

// P5M: macOS Game Mode doubles how often Bluetooth controllers are served.
// Measured with a DualSense: haptics took ~31 ms to arrive with it on and
// ~112 ms with it off. macOS turns it on only for a full-screen game in front.
//
// Decides when to say it is off: a moment after it goes, for a few seconds,
// and again when the player comes back to the window and it is still off.
class GameModeNotice
{
public:
    static constexpr int64_t DELAY_MS = 3000;  // changing apps or going full screen
    static constexpr int64_t SHOW_MS = 12000;

    // `matters`: streaming with haptics over Bluetooth.
    bool update(bool on, bool matters, bool window_active, int64_t now_ms)
    {
        // The state reads as off where macOS does not publish it, so nothing
        // is said until it has been on once on this Mac.
        seen_on |= on;
        const bool came_back = window_active && !was_active;
        was_active = window_active;
        if (on || !matters || !seen_on)
        {
            since = -1;
            return false;
        }
        if (since < 0 || came_back)
            since = now_ms;
        const int64_t off_for = now_ms - since;
        return off_for >= DELAY_MS && off_for < DELAY_MS + SHOW_MS;
    }

    // Kept by the caller between runs: whoever starts in a window would
    // otherwise never be told.
    bool seenOn() const { return seen_on; }
    void setSeenOn(bool seen) { seen_on = seen; }

private:
    bool seen_on = false;
    bool was_active = false;
    int64_t since = -1;
};

// macOS can be told to hold Game Mode on, in a window or behind other apps too.
// That counts for the whole Mac and lasts until it is told otherwise, so it has
// to be handed back: when the stream ends, when P5M quits, and at the next
// start if P5M crashed in between.
class GameModeHold
{
public:
    // `set` holds it on or hands it back to macOS, and says whether it worked.
    // `remember` keeps a note between runs that it is still held.
    GameModeHold(std::function<bool(bool)> set, std::function<void(bool)> remember)
        : set(std::move(set)), remember(std::move(remember)) {}

    // At start, with the note the last run left.
    void recover(bool left_on)
    {
        held |= left_on;
        update(false);
    }

    void update(bool wanted)
    {
        if (wanted == held)
            return;
        held = wanted;
        if (!wanted)
        {
            // Not handed back: the note stays, for the next start to try.
            if (set(false))
                remember(false);
            return;
        }
        // The note first, so that a crash right after is covered too.
        remember(true);
        if (!set(true))
            update(false);
    }

    bool holding() const { return held; }

private:
    std::function<bool(bool)> set;
    std::function<void(bool)> remember;
    bool held = false;
};

} // namespace p5m

// Whether macOS has Game Mode on, for whichever game is in front. False where
// the system does not say.
bool macGameModeOn();

// Apple's gamepolicyctl, which comes with Xcode. Empty without it.
std::string macGameModeTool();

// Holds Game Mode on for the whole Mac, or hands it back to macOS.
bool macSetGameMode(bool on);
