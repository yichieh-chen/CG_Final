#include "app/App.h"
#include "core/Assets.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>

namespace {

int usage(const char* program)
{
    std::fprintf(stderr,
                 "Usage: %s [--size WIDTH HEIGHT] [--view world|top|train] [--no-ui]\n"
                 "       [--track FILE_IN_ASSETS_TRACKS] [--weather sunset|dusk|storm] [--title | --edit | --play | --tour [STOP]]\n"
                 "       [--screenshot out.png [--time SECONDS]]\n"
                 "       [--benchmark [report.txt] [--frames FRAMES_PER_RUN]]\n",
                 program);
    return 2;
}

// Next to the program, wherever it was started from.
std::string besideProgram(const char* program, const char* name)
{
    try {
        return (std::filesystem::absolute(program).parent_path() / name).string();
    } catch (const std::exception&) { // a path that cannot be written as plain text
        return {};
    }
}

} // namespace

int main(int argc, char** argv)
{
    AppOptions options;
    std::optional<StartScreen> start;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const int left = argc - i - 1;
        if (arg == "--screenshot" && left >= 1) {
            options.screenshotPath = argv[++i];
        } else if (arg == "--time" && left >= 1) {
            options.screenshotTime = static_cast<float>(std::atof(argv[++i]));
        } else if (arg == "--size" && left >= 2) {
            options.width = std::atoi(argv[++i]);
            options.height = std::atoi(argv[++i]);
            if (options.width < 64 || options.height < 64)
                return usage(argv[0]);
        } else if (arg == "--view" && left >= 1) {
            const std::string view = argv[++i];
            if (view == "world")
                options.camera = CameraMode::Orbit;
            else if (view == "top")
                options.camera = CameraMode::TopDown;
            else if (view == "train")
                options.camera = CameraMode::Ride;
            else
                return usage(argv[0]);
        } else if (arg == "--track" && left >= 1) {
            options.track = argv[++i];
        } else if (arg == "--weather" && left >= 1) {
            const std::string mood = argv[++i];
            if (mood == "sunset")
                options.mood = Weather::Mood::Sunset;
            else if (mood == "dusk")
                options.mood = Weather::Mood::Dusk;
            else if (mood == "storm")
                options.mood = Weather::Mood::Storm;
            else
                return usage(argv[0]);
        } else if (arg == "--title") {
            start = StartScreen::Title;
        } else if (arg == "--edit") {
            start = StartScreen::Editor;
        } else if (arg == "--benchmark") {
            options.benchmark = true;
            if (left >= 1 && argv[i + 1][0] != '-')
                options.benchmarkPath = argv[++i];
        } else if (arg == "--frames" && left >= 1) {
            options.benchmarkFrames = std::atoi(argv[++i]);
            if (options.benchmarkFrames < 1)
                return usage(argv[0]);
        } else if (arg == "--play") {
            start = StartScreen::Game;
        } else if (arg == "--tour") {
            options.tour = 0;
            if (left >= 1 && argv[i + 1][0] != '-')
                options.tour = std::atoi(argv[++i]) - 1;
        } else if (arg == "--no-ui") {
            options.showUi = false;
        } else {
            return usage(argv[0]);
        }
    }

    // A picture or a view of the track is asked for: that is the editor.
    const bool wantsEditor = !options.screenshotPath.empty() || options.camera || !options.showUi || options.benchmark;
    options.start = start.value_or(wantsEditor ? StartScreen::Editor : StartScreen::Title);

    try {
        options.scoreFile = besideProgram(argv[0], "seatrain_scores.txt");
        if (options.interactive()) // the others must not depend on what somebody has chosen
            options.settingsFile = besideProgram(argv[0], "seatrain_settings.txt");
        initAssets(argv[0]);
        App app(options);
        app.run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Fatal: %s\n", e.what());
        return 1;
    }
    return 0;
}
