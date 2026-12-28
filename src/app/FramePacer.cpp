#include "app/FramePacer.h"

#include "core/Ticker.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {

constexpr double kTick = 1.0 / 60.0;
constexpr double kLongest = 0.1;          // a computer that is slower than this shows the game in slow motion
constexpr double kShortest = 1.0 / 250.0; // more steps than that in a second would be wasted
constexpr double kClose = 0.04;           // a monitor with 58 to 62 pictures per second gets exactly one tick for each

} // namespace

FramePacer::FramePacer()
{
    m_intervals.fill(kTick);
}

FramePacer::Steps FramePacer::next(double elapsed)
{
    const auto mean = [this] { return std::accumulate(m_intervals.begin(), m_intervals.end(), 0.0) / static_cast<double>(kIntervals); };
    // After a longer pause, when something was loaded, the game goes on where it was instead of leaping.
    m_intervals[m_oldest] = std::clamp(elapsed, 0.0, std::min(std::max(4.0 * mean(), kTick), kLongest));
    m_oldest = (m_oldest + 1) % kIntervals;

    const double time = m_left + mean();
    if (time < kShortest) {
        m_left = time;
        return {0, 0.0f};
    }
    m_left = 0.0;
    const double ticks = time / kTick;
    const double whole = std::max(std::round(ticks), 1.0);
    if (std::abs(ticks / whole - 1.0) < kClose)
        return {static_cast<int>(whole), Ticker::kTick};
    const double count = std::ceil(ticks);
    return {static_cast<int>(count), static_cast<float>(time / count)};
}
