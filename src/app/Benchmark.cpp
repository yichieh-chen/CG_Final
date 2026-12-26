#include "app/Benchmark.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace benchmark {

namespace {

constexpr float kTwoPi = 6.28318531f;
constexpr double kTimeLimit = 90000.0; // milliseconds for all runs, with room for loading and slow runs
constexpr int kFewestFrames = 20;
constexpr int kMostFrames = 360;
constexpr double kFluent = 59.0; // frames per second; some displays run a little slower than 60 and cannot be told to stop waiting

std::string number(double value, int decimals)
{
    char text[64];
    std::snprintf(text, sizeof(text), "%.*f", decimals, value);
    return text;
}

// The first column is aligned to the left, the numbers to the right.
std::string table(const std::vector<std::vector<std::string>>& rows)
{
    std::vector<size_t> widths(rows.front().size(), 3);
    for (const auto& row : rows) {
        for (size_t i = 0; i < row.size(); ++i)
            widths[i] = std::max(widths[i], row[i].size());
    }
    std::string text;
    for (size_t r = 0; r < rows.size(); ++r) {
        for (size_t i = 0; i < widths.size(); ++i) {
            const std::string padding(widths[i] - rows[r][i].size(), ' ');
            text += "| " + (i == 0 ? rows[r][i] + padding : padding + rows[r][i]) + " ";
        }
        text += "|\n";
        if (r > 0)
            continue;
        for (size_t i = 0; i < widths.size(); ++i)
            text += "| " + std::string(widths[i] - 1, '-') + (i == 0 ? "- " : ": ");
        text += "|\n";
    }
    return text;
}

} // namespace

PassView cameraAt(float t, float aspect, const Track& track)
{
    PassView view;
    glm::vec3 at;
    if (t < 0.5f) {
        const float x = 2.0f * t;
        const float angle = kTwoPi * x + 0.9f;
        const float radius = 135.0f - 12.0f * std::cos(2.0f * kTwoPi * x); // between the islands, above the hill
        view.eye = {radius * std::sin(angle), 48.0f - 40.0f * std::cos(kTwoPi * x), radius * std::cos(angle)};
        at = {-15.0f, 12.0f, 15.0f};
    } else {
        const Frame f = track.frameAt((2.0f * t - 1.0f) * track.length());
        view.eye = f.position + 6.0f * f.up - 6.0f * f.tangent;
        at = f.position + 5.0f * f.up + 14.0f * f.tangent;
    }
    view.view = glm::lookAt(view.eye, at, glm::vec3(0.0f, 1.0f, 0.0f));
    view.projection = glm::perspective(0.95f, aspect, 0.5f, 1500.0f);
    return view;
}

int framesPerRun(double millisecondsPerFrame, int runs)
{
    const double perRun = kTimeLimit / (std::max(millisecondsPerFrame, 0.1) * static_cast<double>(std::max(runs, 1)));
    return static_cast<int>(std::clamp(perRun - kWarmUpFrames, static_cast<double>(kFewestFrames), static_cast<double>(kMostFrames)));
}

std::string report(const Machine& machine, const std::vector<Run>& runs)
{
    std::string text = "Sea Train benchmark\n\nGPU: " + machine.gpu + "\nOpenGL: " + machine.driver + "\nResolution: " +
                       std::to_string(machine.width) + " x " + std::to_string(machine.height) + ", vertical sync off\n";
    if (runs.empty())
        return text;
    text += "Frames per run: " + std::to_string(runs.front().frames) + ", the same camera path and scene in every run\n\n";

    const double reference = totalTime(runs.front().gpu);
    const bool timed = reference > 0.0;
    std::vector<std::vector<std::string>> rows = {{"Run", "Frame ms", "CPU ms", "GPU ms", "GPU change", "Draw calls", "Triangles"}};
    for (const Run& run : runs) {
        const double gpu = totalTime(run.gpu);
        const double percent = timed ? 100.0 * (gpu / reference - 1.0) : 0.0;
        rows.push_back({run.name, number(run.frameMilliseconds, 2), number(run.cpuMilliseconds, 2), timed ? number(gpu, 2) : "-",
                        &run == &runs.front() || !timed ? "-" : (percent >= 0.0 ? "+" : "") + number(percent, 1) + " %",
                        number(run.drawCalls, 0), number(run.triangles, 0)});
    }
    text += table(rows);
    text += "\nAverages per frame. Frame: from one picture to the next. CPU: simulation and submission.\n"
            "GPU: sum of the passes below, from GL_TIME_ELAPSED queries. GPU change: compared with the first run.\n"
            "The last run repeats the first one. Changes as small as its change are noise.\n"
            "Draw calls and triangles: shadow map, reflection, refraction, main scene, water and caustics.\n";
    if (!timed)
        return text;

    text += "\nGPU milliseconds of each pass\n\n";
    rows = {{"Run"}};
    for (size_t i = 0; i < kFramePassCount; ++i) {
        if (static_cast<FramePass>(i) != FramePass::Interface) // not drawn here
            rows.front().push_back(framePassName(static_cast<FramePass>(i)));
    }
    for (const Run& run : runs) {
        rows.push_back({run.name});
        for (size_t i = 0; i < kFramePassCount; ++i) {
            if (static_cast<FramePass>(i) != FramePass::Interface)
                rows.back().push_back(number(run.gpu[i], 2));
        }
    }
    return text + table(rows);
}

std::string levelReport(const Machine& machine, const std::vector<LevelRun>& levels)
{
    std::vector<std::vector<std::string>> rows = {{"Quality", "Picture", "Frame ms", "GPU ms", "Frames per second", "Draw calls", "Triangles"}};
    std::string answer;
    double most = 0.0; // frames per second
    const char* fastest = "";
    for (const LevelRun& level : levels) {
        const double gpu = totalTime(level.run.gpu);
        const double rate = 1000.0 / std::max(level.run.frameMilliseconds, 1e-3);
        const char* name = qualityName(level.level);
        const glm::ivec2 size = pictureSize(budgetOf(level.level), 1.0f, {machine.width, machine.height});
        rows.push_back({name, std::to_string(size.x) + " x " + std::to_string(size.y), number(level.run.frameMilliseconds, 2),
                        gpu > 0.0 ? number(gpu, 2) : "-", number(rate, 1), number(level.run.drawCalls, 0), number(level.run.triangles, 0)});
        if (answer.empty() && rate >= kFluent)
            answer = std::string("The best quality level that reaches 60 frames per second on this machine is ") + name + ".\n";
        if (rate > most) {
            most = rate;
            fastest = name;
        }
    }
    if (answer.empty())
        answer = std::string("No quality level reaches 60 frames per second on this machine. The fastest one is ") + fastest + " with " + number(most, 1) + ".\n";
    return "\nQuality levels, with all tricks on\n\n" + table(rows) + "\n" + answer;
}

} // namespace benchmark
