#include "macGameMode.h"
#include <cassert>
#include <string>

using p5m::GameModeHold;
using p5m::GameModeNotice;

// What is asked of macOS (+ held on, - handed back) and the note left for the
// next run (1 held, 0 not), in order.
struct Mac
{
    std::string calls;
    bool works = true;
    bool note = false;
    GameModeHold hold{
        [this](bool on) { calls += on ? '+' : '-'; return works; },
        [this](bool held) { calls += held ? '1' : '0'; note = held; }};
};

static void testHold()
{
    // A stream: noted before it is held, handed back once.
    Mac mac;
    mac.hold.recover(false);
    mac.hold.update(false);
    assert(mac.calls.empty());
    mac.hold.update(true);
    mac.hold.update(true);
    assert(mac.calls == "1+" && mac.hold.holding());
    mac.hold.update(false);
    mac.hold.update(false); // quitting after the stream has ended
    assert(mac.calls == "1+-0" && !mac.note);

    // Crashed while held: the next start hands it back.
    Mac crashed;
    crashed.hold.recover(true);
    assert(crashed.calls == "-0" && !crashed.hold.holding());

    // Holding failed: handed back at once, in case it did get through.
    Mac failing;
    failing.works = false;
    failing.hold.update(true);
    assert(failing.calls == "1+-" && !failing.hold.holding());
    // Handing back failed too: the note stays for the next start.
    assert(failing.note);
    failing.works = true;
    failing.hold.recover(failing.note);
    assert(!failing.note);
}

int main()
{
    testHold();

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
