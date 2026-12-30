#pragma once

#include <cstddef>

namespace p5m::haptics {

// How the Bluetooth haptics sender behaves when the link cannot keep up.
// All its reports (10.67 ms of track each) share one slow link, so what is
// queued behind a full link only arrives late.
class LinkFlow
{
public:
    static constexpr std::size_t CEILING_FREE = 320; // ~53 ms: absorbs network bursts
    static constexpr std::size_t CEILING_BUSY = 192; // ~32 ms: the link is behind
    static constexpr int BUSY_HOLD = 24;             // ~250 ms since every slot was taken

    // Once per report period.
    void tick(bool slots_full)
    {
        if (slots_full)
            hold = BUSY_HOLD;
        else if (hold > 0)
            --hold;
    }
    bool busy() const { return hold > 0; }

    // Track kept waiting. A link slower than the track loses the difference
    // whatever this is, so while behind a shorter queue only means less delay.
    std::size_t ceiling() const { return busy() ? CEILING_BUSY : CEILING_FREE; }

    // Silence after silence changes nothing in the hand: with reports still on
    // the way it only delays the next effect. The first silent block always
    // goes, since it is what stops the coil.
    static bool skipSilence(int silent_blocks, std::size_t in_flight)
    {
        return silent_blocks >= 2 && in_flight >= 2;
    }

private:
    int hold = 0;
};

} // namespace p5m::haptics
