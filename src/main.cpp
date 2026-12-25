#include "app/App.h"
#include "core/Assets.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>

namespace {

int usage(const char* program)
{
    std::fprintf(stderr,
                 "Usage: %s [--size WIDTH HEIGHT] [--view world|top|train] [--no-ui]\n"
                 "       [--track FILE_IN_ASSETS_TRACKS] [--play]\n"
                 "       [--screenshot out.png [--time SECONDS]]\n"
                 "       [--benchmark [report.txt] [--frames FRAMES_PER_RUN]]\n",
                 program);
    return 2;
}

} // namespace

int main(int argc, char** argv)
{
    AppOptions options;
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
        } else if (arg == "--benchmark") {
            options.benchmark = true;
            if (left >= 1 && argv[i + 1][0] != '-')
                options.benchmarkPath = argv[++i];
        } else if (arg == "--frames" && left >= 1) {
            options.benchmarkFrames = std::atoi(argv[++i]);
            if (options.benchmarkFrames < 1)
                return usage(argv[0]);
        } else if (arg == "--play") {
            options.play = true;
        } else if (arg == "--no-ui") {
            options.showUi = false;
        } else {
            return usage(argv[0]);
        }
    }

    try {
        initAssets(argv[0]);
        App app(options);
        app.run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Fatal: %s\n", e.what());
        return 1;
    }
    return 0;
}
