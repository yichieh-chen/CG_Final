#include "render/Quality.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {

// Milliseconds of work for one picture. The display waits 16.7 ms for it.
constexpr double kTooMuch = 15.5;
constexpr double kAim = 13.5;
constexpr double kFitsOnTitle = 12.0; // the big wave in the storm costs a quarter more than the title page

} // namespace

const char* qualityName(Quality quality)
{
    constexpr const char* kNames[] = {"Low", "Medium", "High"};
    return kNames[static_cast<int>(quality)];
}

RenderBudget budgetOf(Quality quality)
{
    RenderBudget b;
    if (quality == Quality::High)
        return b;
    // What the waves blur anyway comes first: in full size the view below the water costs almost as much as the main one.
    b.mostPixels = 1920 * 1080;
    b.shading = 1;
    b.shadingInWater = 0;
    b.refractionDivisor = 2;
    if (quality == Quality::Medium)
        return b;
    b.mostPixels = 1280 * 720; // the size that dots and ink lines are designed for
    b.shading = 0;
    b.shadowSize = 1024;
    b.surfaceCells = 224;
    b.causticSize = 512;
    b.causticCells = 144;
    b.skySize = 256;
    b.smallFormats = true;
    return b;
}

glm::ivec2 pictureSize(const RenderBudget& budget, float scale, const glm::ivec2& window)
{
    const glm::dvec2 size(window);
    double fit = 1.0;
    if (budget.mostPixels > 0)
        fit = std::min(std::sqrt(budget.mostPixels / std::max(size.x * size.y, 1.0)), 1.0);
    return glm::ivec2(glm::round(fit * static_cast<double>(scale) * size));
}

void DynamicResolution::reset()
{
    change(0);
    m_wait = kShortestWait;
    m_wentUp = false;
}

void DynamicResolution::change(int step)
{
    m_step = step;
    m_pictures = 0;
    m_seconds = m_room = 0.0;
}

double DynamicResolution::typicalWork(int pictures) const
{
    const int size = static_cast<int>(m_work.size());
    std::array<double, 16> sorted{};
    for (int i = 0; i < pictures; ++i)
        sorted[static_cast<size_t>(i)] = m_work[static_cast<size_t>((m_pictures - 1 - i) % size)];
    std::sort(sorted.begin(), sorted.begin() + pictures);
    const int used = pictures - pictures / 8; // one stall does not make a slow machine
    return std::accumulate(sorted.begin(), sorted.begin() + used, 0.0) / used;
}

// Down as soon as the last pictures were too slow, and at once as far as it takes. Up one step at a time, after some
// seconds in which the larger picture would have been fast enough all the time. When such a step fails, the next one
// waits twice as long, so that a load near the limit does not make the picture swing.
void DynamicResolution::update(double workMilliseconds, double seconds)
{
    constexpr double kPause = 1.0;        // seconds between two changes
    constexpr double kProof = 30.0;       // a step up that lasts this long was right
    constexpr double kLongestWait = 60.0;
    constexpr int kLate = 4;              // measurements that still belong to the old size
    constexpr int kFewest = 5;            // pictures to judge by

    m_seconds += seconds;
    m_work[static_cast<size_t>(m_pictures) % m_work.size()] = workMilliseconds;
    ++m_pictures;
    if (!enabled || m_seconds < kPause || m_pictures < kLate + kFewest)
        return;

    // As if all of the work grew with the number of pixels.
    const auto grown = [this](double work, int step) {
        const float side = kScales[static_cast<size_t>(step)] / kScales[static_cast<size_t>(m_step)];
        return work * static_cast<double>(side * side);
    };
    const int smallest = static_cast<int>(kScales.size()) - 1;
    const double work = typicalWork(std::min(m_pictures - kLate, static_cast<int>(m_work.size())));
    if (work > kTooMuch && m_step < smallest) {
        int step = m_step + 1;
        while (step < smallest && grown(work, step) > kAim)
            ++step;
        m_wait = m_wentUp && m_seconds < kProof ? std::min(2.0 * m_wait, kLongestWait) : kShortestWait;
        m_wentUp = false;
        change(step);
        return;
    }
    const bool room = m_step > 0 && grown(work, m_step - 1) < kAim;
    m_room = room ? m_room + seconds : 0.0;
    if (m_room >= m_wait) {
        m_wentUp = true;
        change(m_step - 1);
    }
}

double DynamicResolution::workWithoutTimer(double intervalMilliseconds, double periodMilliseconds)
{
    // In time: nobody knows how much room was left. Say half of it, so that a step up is tried now and then.
    if (intervalMilliseconds < 1.2 * periodMilliseconds)
        return 0.5 * 16.7;
    // Too late: the display has rounded up to whole periods, so half of the last one was wasted on average. When every
    // other picture is late, the mean must be too much.
    return std::max(intervalMilliseconds - 0.5 * periodMilliseconds, 1.5 * 16.7);
}

std::optional<Quality> QualityTrial::update(double workMilliseconds, double seconds)
{
    constexpr double kWarmUp = 0.6; // seconds until the shadows are cached and the timer tells of this level
    constexpr double kMeasured = 1.5;
    constexpr int kFewest = 3;

    m_seconds += seconds;
    if (workMilliseconds <= 0.0 || m_seconds < kWarmUp)
        return std::nullopt;
    m_work += workMilliseconds;
    m_span += seconds;
    ++m_pictures;
    if (m_seconds < kMeasured || m_pictures < kFewest)
        return std::nullopt;
    if (m_work > 1.5 * 1000.0 * m_span) { // the work on a picture cannot last longer than the time to the next one
        *this = QualityTrial();
        return std::nullopt;
    }
    if (m_work / m_pictures <= kFitsOnTitle)
        return m_level;
    if (m_level == Quality::Medium)
        return Quality::Low;
    *this = QualityTrial();
    m_level = Quality::Medium;
    return std::nullopt;
}
