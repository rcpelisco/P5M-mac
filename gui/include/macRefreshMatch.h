#pragma once

#include <cmath>
#include <cstddef>
#include <vector>

namespace p5m::display {

// True when a screen at `refresh` Hz shows each frame of a `fps` stream for the
// same number of refreshes. 59.94 counts as 60: one repeat every 17 s.
inline bool refreshMatchesStream(double refresh, double fps)
{
    if (!std::isfinite(refresh) || !std::isfinite(fps) || refresh < 1 || fps < 1)
        return false;
    const double multiple = std::round(refresh / fps);
    return multiple >= 1 && std::abs(refresh - multiple * fps) <= 0.002 * multiple * fps;
}

// Which of the screen's modes (their refresh rates, same resolution as now) to
// use for the stream: the fastest even multiple, closest to exact. -1 to leave
// the screen alone: it already matches, its rate is unknown (0, as built-in
// panels may report), or nothing it offers is better.
inline int chooseStreamRefresh(double current, double fps, const std::vector<double> &rates)
{
    if (!std::isfinite(current) || current < 1 || refreshMatchesStream(current, fps))
        return -1;
    int best = -1;
    double best_multiple = 0, best_error = 0;
    for (std::size_t i = 0; i < rates.size(); ++i) {
        if (!refreshMatchesStream(rates[i], fps))
            continue;
        const double multiple = std::round(rates[i] / fps);
        const double error = std::abs(rates[i] - multiple * fps);
        if (best < 0 || multiple > best_multiple || (multiple == best_multiple && error < best_error)) {
            best = int(i);
            best_multiple = multiple;
            best_error = error;
        }
    }
    return best;
}

} // namespace p5m::display
