#pragma once

#include <cmath>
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

    // Measured with a DualSense and Game Mode on: the link delivers ~65 reports
    // a second and the track needs 94 of one block, so a sustained vibration
    // lost a quarter of itself. With reports still on the way and a second block
    // already waiting, both go together. An isolated hit never waits for this.
    static bool pair(std::size_t queued_after_first, std::size_t block, std::size_t in_flight)
    {
        return in_flight >= 2 && queued_after_first >= block;
    }

private:
    int hold = 0;
};

// How much stronger than the console's own level the track is played.
constexpr float strengthBoost(int level)
{
    return level <= 0 ? 1.0f : level == 1 ? 1.5f : 2.0f;
}

// Where a boosted track starts being rounded off.
constexpr float LIMIT_KNEE = 0.6f;

// `v` is a sample from -1 to 1. Doubling the track with a plain clip felt
// rough, because the peaks came out square: past the knee they bend instead,
// and never go over full scale. No boost leaves the track exactly as it came.
inline float boosted(float v, float boost)
{
    if (boost <= 1.0f)
        return v;
    const float x = std::fabs(v) * boost;
    if (x <= LIMIT_KNEE)
        return v * boost;
    // Scaled so that full scale stays full scale: never softer than it came.
    const auto bend = [](float at) { return std::tanh((at - LIMIT_KNEE) / (1.0f - LIMIT_KNEE)); };
    const float y = LIMIT_KNEE + (1.0f - LIMIT_KNEE) * bend(x) / bend(boost);
    return std::copysign(std::fmin(y, 1.0f), v);
}

} // namespace p5m::haptics
