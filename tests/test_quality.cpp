// The quality levels, the size of the picture on a slow machine, and the choice at the first start.
#include "app/Benchmark.h"
#include "check.h"
#include "render/Quality.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

auto values(const RenderBudget& b)
{
    return std::make_tuple(b.mostPixels, b.shading, b.shadingInWater, b.shadowSize, b.refractionDivisor, b.surfaceCells, b.causticSize, b.causticCells, b.skySize, b.smallFormats);
}

void testLevels()
{
    const RenderBudget high = budgetOf(Quality::High);
    const RenderBudget medium = budgetOf(Quality::Medium);
    const RenderBudget low = budgetOf(Quality::Low);
    CHECK(values(high) == values(RenderBudget{}) && high.mostPixels == 0); // the picture without any choice

    // A level knows nothing of the one before.
    for (const Quality q : {Quality::Low, Quality::High, Quality::Low, Quality::Medium, Quality::High, Quality::Medium, Quality::Low})
        CHECK(values(budgetOf(q)) == values(q == Quality::High ? high : q == Quality::Medium ? medium : low));

    // Never more work than on the level above, and less in some way.
    const auto notMore = [](const RenderBudget& a, const RenderBudget& b) {
        const auto pixels = [](const RenderBudget& budget) { return budget.mostPixels == 0 ? 1 << 30 : budget.mostPixels; };
        return pixels(a) <= pixels(b) && a.shading <= b.shading && a.shadingInWater <= b.shadingInWater && a.shadowSize <= b.shadowSize
            && a.refractionDivisor >= b.refractionDivisor && a.surfaceCells <= b.surfaceCells && a.causticSize <= b.causticSize
            && a.causticCells <= b.causticCells && a.skySize <= b.skySize && (a.smallFormats || !b.smallFormats) && values(a) != values(b);
    };
    CHECK(notMore(low, medium) && notMore(medium, high));
    for (const RenderBudget& b : {low, medium, high})
        CHECK(b.surfaceCells % 16 == 0 && b.causticCells % 16 == 0); // the grids are cut into tiles of 16 cells
    CHECK(std::string(qualityName(Quality::Low)) == "Low" && std::string(qualityName(Quality::High)) == "High");
}

void testPictureSize()
{
    const RenderBudget high = budgetOf(Quality::High);
    const RenderBudget low = budgetOf(Quality::Low);
    CHECK(pictureSize(high, 1.0f, {3840, 2160}) == glm::ivec2(3840, 2160));
    CHECK(pictureSize(budgetOf(Quality::Medium), 1.0f, {1920, 1080}) == glm::ivec2(1920, 1080));
    CHECK(pictureSize(budgetOf(Quality::Medium), 1.0f, {3840, 2160}) == glm::ivec2(1920, 1080));
    CHECK(pictureSize(low, 1.0f, {1920, 1080}) == glm::ivec2(1280, 720));
    CHECK(pictureSize(high, 0.6f, {1280, 720}) == glm::ivec2(768, 432));
    CHECK(pictureSize(low, 0.6f, {1920, 1080}) == glm::ivec2(768, 432));
    // Small windows stay as they are, and a minimised one has no picture.
    for (const RenderBudget& b : {low, high}) {
        CHECK(pictureSize(b, 1.0f, {1280, 720}) == glm::ivec2(1280, 720) && pictureSize(b, 1.0f, {333, 777}) == glm::ivec2(333, 777));
        CHECK(pictureSize(b, 1.0f, {0, 0}) == glm::ivec2(0, 0));
    }
    // The shape stays the same, whatever the window looks like.
    for (const glm::ivec2 window : {glm::ivec2(2560, 1080), glm::ivec2(1080, 1920), glm::ivec2(3000, 700)}) {
        const glm::ivec2 size = pictureSize(low, 1.0f, window);
        CHECK(size.x * size.y <= 1280 * 720 + size.x + size.y);
        CHECK(std::abs(static_cast<double>(size.x) / size.y - static_cast<double>(window.x) / window.y) < 0.01);
    }
}

// A machine that needs a certain time for a picture of full size: plus or minus an eighth, and now and then three
// times as long. Its display shows 60 pictures a second at most.
class Machine {
public:
    explicit Machine(double fullWork) : work(fullWork) { resolution.enabled = true; }

    double work; // milliseconds
    double seconds = 0.0;
    bool hasTimer = true;
    int changes = 0;
    double shortestPause = 1e9; // between two changes
    double lastChange = -1e9;
    DynamicResolution resolution;

    void run(double duration)
    {
        for (const double end = seconds + duration; seconds < end;) {
            const double scale = static_cast<double>(resolution.scale());
            const double spike = random() < 0.02 ? 3.0 : 1.0;
            const double picture = work * scale * scale * (0.875 + 0.25 * random()) * spike;
            constexpr double kPeriod = 1000.0 / 60.0;
            const double interval = kPeriod * std::ceil(picture / kPeriod);
            seconds += 0.001 * interval;
            m_late.push_back(picture); // the times arrive some pictures later
            const double measured = m_late[std::max<size_t>(m_late.size(), 3) - 3];
            resolution.update(hasTimer ? measured : DynamicResolution::workWithoutTimer(interval, kPeriod), 0.001 * interval);
            const double now = static_cast<double>(resolution.scale());
            CHECK(now > 0.599 && now < 1.001);
            if (now == scale)
                continue;
            ++changes;
            shortestPause = std::min(shortestPause, seconds - lastChange);
            lastChange = seconds;
        }
    }

private:
    double random() // 0 to 1, the same in every run
    {
        m_state = m_state * 1664525u + 1013904223u;
        return static_cast<double>(m_state >> 8) / static_cast<double>(1 << 24);
    }

    std::uint32_t m_state = 12345;
    std::vector<double> m_late;
};

void testDynamicResolution()
{
    Machine fast(9.0);
    fast.run(120.0);
    CHECK(fast.changes == 0 && fast.resolution.scale() == 1.0f);

    // Far too slow: at once as far down as it has to be, within little more than a second.
    Machine slow(26.0);
    slow.run(1.5);
    CHECK(slow.changes == 1 && slow.resolution.scale() < 0.75f && slow.resolution.scale() > 0.65f);
    slow.run(60.0);
    CHECK(slow.changes == 1);
    Machine hopeless(150.0);
    hopeless.run(4.0);
    CHECK(hopeless.changes == 1 && hopeless.resolution.scale() == 0.6f);
    hopeless.run(60.0);
    CHECK(hopeless.changes == 1);

    // The load falls: the size comes back one step at a time and with patience.
    slow.work = 7.0;
    const double before = slow.seconds;
    slow.run(3.0);
    CHECK(slow.resolution.scale() < 0.75f);
    float scale = slow.resolution.scale();
    while (slow.resolution.scale() < 1.0f && slow.seconds < before + 60.0) {
        slow.run(0.1);
        CHECK(slow.resolution.scale() < scale + 0.11f);
        scale = slow.resolution.scale();
    }
    CHECK(slow.resolution.scale() == 1.0f && slow.seconds > before + 10.0 && slow.seconds < before + 20.0);

    // Whatever the load is, the size settles. A minute of ups and downs every 10 seconds would be 12 changes.
    for (double work = 6.0; work < 70.0; work += 0.5) {
        for (const bool hasTimer : {true, false}) {
            Machine machine(work);
            machine.hasTimer = hasTimer;
            machine.run(30.0);
            machine.changes = 0;
            machine.run(120.0);
            CHECK(machine.shortestPause > 0.999);
            CHECK(machine.changes <= (hasTimer ? 2 : 8));
        }
    }

    // Off means the full size, now and later.
    Machine off(100.0);
    off.resolution.enabled = false;
    off.run(5.0);
    CHECK(off.resolution.scale() == 1.0f && off.changes == 0);
    hopeless.resolution.enabled = false;
    CHECK(hopeless.resolution.scale() == 1.0f);
    hopeless.resolution.enabled = true;
    hopeless.resolution.reset();
    CHECK(hopeless.resolution.scale() == 1.0f);
}

// What the title page would find out about a machine that needs these times on High, Medium and Low.
struct Found {
    std::optional<Quality> level;
    Quality last = Quality::High;
    double seconds = 0.0;
};
Found tryOut(double high, double medium, double low, double clockError = 1.0)
{
    QualityTrial trial;
    Found found;
    double measured = 0.0; // of the picture before
    while (!found.level && found.seconds < 30.0) {
        const double work = trial.level() == Quality::High ? high : trial.level() == Quality::Medium ? medium : low;
        const double seconds = std::max(0.001 * work, 1.0 / 60.0);
        found.level = trial.update(clockError * measured, seconds);
        found.last = trial.level();
        found.seconds += seconds;
        measured = work;
    }
    return found;
}

void testTrial()
{
    CHECK(tryOut(5.0, 3.0, 1.0).level == Quality::High && tryOut(5.0, 3.0, 1.0).seconds < 2.0);
    CHECK(tryOut(19.0, 9.0, 4.0).level == Quality::Medium);
    CHECK(tryOut(60.0, 30.0, 12.0).level == Quality::Low && tryOut(60.0, 30.0, 12.0).seconds < 5.0);
    CHECK(tryOut(900.0, 700.0, 500.0).level == Quality::Low); // no graphics card at all
    // A driver without a clock, or with one that counts something else.
    for (const double error : {0.0, 80.0}) {
        const Found none = tryOut(19.0, 9.0, 4.0, error);
        CHECK(!none.level && none.last == Quality::High);
    }
}

void testLevelReport()
{
    const auto runs = [](double high, double medium, double low) {
        std::vector<benchmark::LevelRun> levels;
        for (const auto& [level, milliseconds] : {std::make_pair(Quality::High, high), std::make_pair(Quality::Medium, medium), std::make_pair(Quality::Low, low)}) {
            benchmark::Run run{qualityName(level), 100};
            run.frameMilliseconds = milliseconds;
            levels.push_back({level, run});
        }
        return levels;
    };
    const benchmark::Machine machine{"Some GPU", "4.1", 1920, 1080};
    const auto says = [&](const std::vector<benchmark::LevelRun>& levels, const char* words) {
        return benchmark::levelReport(machine, levels).find(words) != std::string::npos;
    };
    CHECK(says(runs(8.0, 5.0, 2.0), "machine is High."));
    CHECK(says(runs(20.0, 16.6, 5.0), "machine is Medium.") && says(runs(20.0, 16.68, 5.0), "machine is Medium."));
    CHECK(says(runs(40.0, 25.0, 10.0), "machine is Low.") && says(runs(40.0, 25.0, 10.0), "1280 x 720"));
    CHECK(says(runs(100.0, 50.0, 25.0), "No quality level") && says(runs(100.0, 50.0, 25.0), "is Low with 40.0."));
}

} // namespace

int main()
{
    testLevels();
    testPictureSize();
    testDynamicResolution();
    testTrial();
    testLevelReport();
    return 0;
}
