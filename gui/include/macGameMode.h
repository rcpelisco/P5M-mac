// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <cstdint>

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

} // namespace p5m

// Whether macOS has Game Mode on, for whichever game is in front. False where
// the system does not say.
bool macGameModeOn();
