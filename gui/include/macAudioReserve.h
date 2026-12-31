#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace p5m::audio {

// How late a packet comes, compared with the most punctual one of the last
// 10 to 20 s. The gap to the previous packet does not show it: when all of them
// come 130 ms late, the gaps stay at 10 ms and the queue still runs dry.
class Lateness
{
public:
    // `due` is when the packet should have come, on any clock of its own.
    double late(double now_ms, double due_ms)
    {
        const double offset = now_ms - due_ms;
        if(!started || now_ms - since >= 10'000.0)
        {
            before = started ? best : offset;
            best = offset;
            since = now_ms;
            started = true;
        }
        best = std::min(best, offset);
        return offset - std::min(best, before);
    }

private:
    bool started = false;
    double best = 0, before = 0, since = 0;
};

// How much sound waits before it is played, so that late packets are not
// heard. Every millisecond of it is delay, so it follows the network: up when
// the queue runs dry, back down when the packets have come in evenly.
//
// The numbers come from replaying recorded sessions (2234 windows of 10 s).
// Windows with a dropout, with the fixed 80 ms ceiling and with this one:
// 129 -> 66 in a session with an hour of 80 to 120 ms gaps, 68 -> 54 in all
// the others, whose average reserve went from 48 to 54 ms.
class Reserve
{
public:
    static constexpr double CALM_CEILING = 80.0;
    // Only while dropouts keep coming.
    static constexpr double ROUGH_CEILING = 120.0;
    static constexpr uint64_t ROUGH_WITHIN_US = 300'000'000; // two dropouts this close
    static constexpr uint64_t HOLD_US = 120'000'000;         // give nothing back this soon after one
    static constexpr uint64_t SAME_HICCUP_US = 10'000'000;   // one stall can empty the queue several times

    void dropout(uint64_t now_us)
    {
        if(newest && now_us - newest < SAME_HICCUP_US)
            return;
        previous = newest;
        newest = now_us;
    }

    // Whether a longer queue would have covered this gap. An outage far
    // longer than the queue empties any queue worth having: growing for it
    // would only add delay.
    bool covers(double target, double gap, uint64_t now_us) const
    {
        return gap <= target + 30.0 || (rough(now_us) && gap <= ROUGH_CEILING);
    }

    double raised(double target, double gap, uint64_t now_us)
    {
        if(!covers(target, gap, now_us))
            return target;
        clean = 0;
        // Upward to the same 2.5 ms steps used when giving delay back.
        const double needed = std::ceil((gap + STEP) / STEP) * STEP;
        const double ceiling = std::max(target, rough(now_us) ? ROUGH_CEILING : CALM_CEILING);
        return std::min(ceiling, std::max(target + 5.0, needed));
    }

    // After each 10 s window. Three *new* clean ones for each reduction, never
    // below the packet spacing still seen on this connection.
    double afterWindow(double target, double block, double gap, bool spare, uint64_t now_us)
    {
        if(!spare || target - STEP < std::max(block, gap + STEP) || (rough(now_us) && now_us - newest < HOLD_US))
        {
            clean = 0;
            return target;
        }
        clean_gap = clean ? std::max(clean_gap, gap) : gap;
        if(++clean < 3)
            return target;
        clean = 0;
        double step = STEP;
        if(target > CALM_CEILING)
        {
            // That high it was only for the rough patch: give it back sooner.
            const double unused = target - std::max(block, clean_gap + STEP);
            step = std::clamp(std::floor(unused / 4.0 / STEP) * STEP, STEP, 10.0);
        }
        return target - step;
    }

private:
    static constexpr double STEP = 2.5;

    bool rough(uint64_t now_us) const { return previous && now_us - previous <= ROUGH_WITHIN_US; }

    uint64_t newest = 0, previous = 0; // dropouts
    unsigned clean = 0;
    double clean_gap = 0; // largest gap in the clean windows so far
};
}
