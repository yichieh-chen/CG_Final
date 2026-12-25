#include "app/App.h"
#include "core/Assets.h"

#include <cstdio>
#include <exception>
#include <string>

int main(int argc, char** argv)
{
    AppOptions options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--screenshot" && i + 1 < argc) {
            options.screenshotPath = argv[++i];
        } else {
            std::fprintf(stderr, "Usage: %s [--screenshot out.png]\n", argv[0]);
            return 2;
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
