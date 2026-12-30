#include "macGameMode.h"
#include <cassert>

using p5m::GameModeNotice;

int main()
{
    // Never seen on (older macOS, or turned off by the user): stay quiet.
    GameModeNotice never;
    for (int64_t t = 0; t < 60000; t += 250)
        assert(!never.update(false, true, true, t));

    // Seen in an earlier run: a windowed start is told, once.
    GameModeNotice windowed;
    windowed.setSeenOn(true);
    assert(!windowed.update(false, true, true, 0));
    assert(windowed.update(false, true, true, 3000));
    assert(!windowed.update(false, true, true, 15000));
    assert(!windowed.update(false, true, true, 600000));
    assert(!never.seenOn());

    GameModeNotice n;
    assert(!n.update(true, true, true, 0));
    // Off: a short wait, then a few seconds on screen, then gone.
    assert(!n.update(false, true, true, 1000));
    assert(!n.update(false, true, true, 3999));
    assert(n.update(false, true, true, 4000));
    assert(n.update(false, true, true, 15999));
    assert(!n.update(false, true, true, 16000));
    // Playing behind another app does not repeat it; coming back does.
    assert(!n.update(false, true, false, 20000));
    assert(!n.update(false, true, true, 30000));
    assert(n.update(false, true, true, 33000));
    // Back on: gone at once, and the next time counts from zero.
    assert(!n.update(true, true, true, 33250));
    assert(!n.update(false, true, true, 33500));
    assert(n.update(false, true, true, 36500));
    // No Bluetooth haptics, or no stream: nothing to say.
    assert(!n.update(false, false, true, 36750));
    assert(!n.update(false, true, true, 37000));
    // A quick trip through another app says nothing.
    assert(!n.update(true, true, true, 38000));
    assert(!n.update(false, true, false, 38250));
    assert(!n.update(false, true, true, 40000));
    assert(!n.update(true, true, true, 40250));
}
