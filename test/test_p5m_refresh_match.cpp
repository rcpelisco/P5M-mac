#include "macRefreshMatch.h"
#include <cassert>
#include <limits>

using namespace p5m::display;

int main()
{
    // 75 Hz desktop, 60 fps stream: the case this exists for.
    assert(chooseStreamRefresh(75, 60, {50, 60, 75}) == 1);
    // A 30 fps stream also fits 60 Hz, better than 30.
    assert(chooseStreamRefresh(75, 30, {30, 50, 60, 75}) == 2);
    // The fastest multiple wins, and the exact rate over its NTSC twin.
    assert(chooseStreamRefresh(144, 60, {60, 119.88, 120, 144}) == 2);
    assert(chooseStreamRefresh(75, 60, {59.94, 60}) == 1);
    assert(chooseStreamRefresh(75, 60, {59.94, 75}) == 0);
    // Already even: never touched.
    for (double rate : {59.94, 60.0, 120.0, 240.0})
        assert(chooseStreamRefresh(rate, 60, {60, 120, 240}) == -1);
    // Nothing better, or nothing known.
    assert(chooseStreamRefresh(75, 60, {50, 75}) == -1);
    assert(chooseStreamRefresh(75, 60, {}) == -1);
    assert(chooseStreamRefresh(0, 60, {60}) == -1);
    assert(chooseStreamRefresh(75, 0, {60}) == -1);
    assert(chooseStreamRefresh(std::numeric_limits<double>::quiet_NaN(), 60, {60}) == -1);
    assert(!refreshMatchesStream(30, 60));
    assert(!refreshMatchesStream(50, 60));
}
