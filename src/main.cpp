#include "app/App.h"
#include "core/Assets.h"
#include "core/Platform.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>

namespace {

constexpr const char* kHelp = R"(Usage: SeaTrain [options]

What to begin with
  --title                  the title page (this is the default)
  --edit                   the track editor
  --play                   a round on Normal
  --park [RIDE]            the lost park, or at once one of its rides: rockets, ship, wheel, coaster,
                           ghosts, circle, dragon, battle; intro is the film that tells the story
  --tour [STOP]            the guided tour, from this stop on
  --cut short|full         the tour in 166 seconds, for a video, or all of it (default)

The view
  --size WIDTH HEIGHT      of the window (default 1280 720)
  --view world|top|train   camera of the editor
  --track FILE             from assets/tracks
  --weather sunset|dusk|storm
  --no-ui                  only the picture, without any writing
  --style NAME             Comic, Realistic, Pencil or Woodblock
  --decorate               the stickers of the train, in the editor
  --stickers FILE          a train with these stickers, also for pictures and videos

Pictures
  --screenshot FILE.png [--time SECONDS]
                           saves one picture after so many seconds
  --tour-shot STOP SECONDS FILE.png
                           saves one picture of the tour (default size 1920 1080)

Video: pictures and sound for ffmpeg, on any computer, however slow it is
  --record FOLDER          together with --tour, --play, --title or --edit;
                           with --play the computer plays (default size 1920 1080)
  --fps 60|30              pictures per second (default 60)
  --seconds S              length (default: the whole tour, 60 for all others)
  --continue               keeps the pictures that are there already
  --frames FIRST LAST      only these pictures, so that several processes can share
                           the work; the one with picture 0 also saves the sound
  --sound-only             no pictures; with --frames only the sound of that part
  --png                    PNG instead of JPG
  --mp4 FILE.mp4           calls ffmpeg at the end, which must be installed

Speed
  --benchmark [REPORT.txt] [--frames FRAMES_PER_RUN]
)";

int usage()
{
    std::fputs(kHelp, stderr);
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
    platform::closeOwnTerminal();
    AppOptions options;
    std::optional<StartScreen> start;
    RecordOptions record;
    bool sizeChosen = false;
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
            sizeChosen = true;
            if (options.width < 64 || options.height < 64)
                return usage();
        } else if (arg == "--view" && left >= 1) {
            const std::string view = argv[++i];
            if (view == "world")
                options.camera = CameraMode::Orbit;
            else if (view == "top")
                options.camera = CameraMode::TopDown;
            else if (view == "train")
                options.camera = CameraMode::Ride;
            else
                return usage();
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
                return usage();
        } else if (arg == "--style" && left >= 1) {
            const std::string name = argv[++i];
            for (int k = 0; k < kArtStyleCount; ++k) {
                if (name == artStyleName(static_cast<ArtStyle>(k)))
                    options.style = static_cast<ArtStyle>(k);
            }
            if (!options.style)
                return usage();
        } else if (arg == "--title") {
            start = StartScreen::Title;
        } else if (arg == "--edit") {
            start = StartScreen::Editor;
        } else if (arg == "--benchmark") {
            options.benchmark = true;
            if (left >= 1 && argv[i + 1][0] != '-')
                options.benchmarkPath = argv[++i];
        } else if (arg == "--frames" && left >= 2 && argv[i + 2][0] != '-') {
            record.firstPicture = std::atoi(argv[++i]);
            record.lastPicture = std::atoi(argv[++i]);
            if (record.firstPicture < 0 || record.lastPicture < record.firstPicture)
                return usage();
        } else if (arg == "--frames" && left >= 1) {
            options.benchmarkFrames = std::atoi(argv[++i]);
            if (options.benchmarkFrames < 1)
                return usage();
        } else if (arg == "--play") {
            start = StartScreen::Game;
        } else if (arg == "--park") {
            start = StartScreen::Game;
            options.park = true;
            if (left >= 1 && argv[i + 1][0] != '-') {
                const std::string ride = argv[++i];
                constexpr const char* kNames[] = {"rockets", "ship", "wheel", "coaster", "ghosts", "circle", "dragon"};
                for (int k = 0; k < park::kStops; ++k) {
                    if (ride == kNames[k])
                        options.ride = static_cast<park::RideId>(k);
                }
                options.lastBattle = ride == "battle";
                options.opening = ride == "intro";
                if (!options.ride && !options.lastBattle && !options.opening)
                    return usage();
            }
        } else if (arg == "--tour") {
            options.tour = 0;
            if (left >= 1 && argv[i + 1][0] != '-')
                options.tour = std::atoi(argv[++i]) - 1;
        } else if (arg == "--cut" && left >= 1) {
            const std::string cut = argv[++i];
            if (cut != "short" && cut != "full")
                return usage();
            options.shortTour = cut == "short";
        } else if (arg == "--tour-shot" && left >= 3) {
            options.tour = std::atoi(argv[++i]) - 1;
            record.seconds = std::max(static_cast<float>(std::atof(argv[++i])), 0.01f); // 0 would mean the whole tour
            record.still = argv[++i];
        } else if (arg == "--record" && left >= 1) {
            record.folder = argv[++i];
        } else if (arg == "--fps" && left >= 1) {
            record.fps = std::atoi(argv[++i]);
            if (record.fps != 60 && record.fps != 30)
                return usage();
        } else if (arg == "--seconds" && left >= 1) {
            record.seconds = static_cast<float>(std::atof(argv[++i]));
        } else if (arg == "--continue") {
            record.resume = true;
        } else if (arg == "--sound-only") {
            record.soundOnly = true;
        } else if (arg == "--png") {
            record.png = true;
        } else if (arg == "--mp4" && left >= 1) {
            record.movie = argv[++i];
        } else if (arg == "--decorate") {
            start = StartScreen::Editor;
            options.decorate = true;
        } else if (arg == "--stickers" && left >= 1) {
            options.stickerFile = argv[++i];
        } else if (arg == "--no-ui") {
            options.showUi = false;
        } else if (arg == "--help" || arg == "-h") {
            std::fputs(kHelp, stdout);
            return 0;
        } else {
            return usage();
        }
    }

    // A picture or a view of the track is asked for: that is the editor.
    const bool wantsEditor = !options.screenshotPath.empty() || options.camera || !options.showUi || options.benchmark;
    options.start = start.value_or(wantsEditor ? StartScreen::Editor : StartScreen::Title);

    if (!record.movie.empty() && record.folder.empty()) {
        std::fprintf(stderr, "--mp4 also needs --record FOLDER, where the pictures go.\n");
        return 2;
    }
    if (!record.folder.empty() || !record.still.empty()) {
        if (sizeChosen) {
            record.width = options.width;
            record.height = options.height;
        }
        if (record.width % 2 || record.height % 2) {
            std::fprintf(stderr, "Width and height of a video have to be even numbers.\n");
            return 2;
        }
        options.record = record;
    }

    try {
        if (!options.record)
            options.scoreFile = besideProgram(argv[0], "seatrain_scores.txt");
        if (options.interactive()) { // the others must not depend on what somebody has chosen
            options.settingsFile = besideProgram(argv[0], "seatrain_settings.txt");
            if (options.stickerFile.empty())
                options.stickerFile = besideProgram(argv[0], "seatrain_stickers.txt");
        }
        options.stickerFolder = besideProgram(argv[0], "my_stickers");
        initAssets(argv[0]);
        App app(options);
        app.run();
    } catch (const std::exception& e) {
        platform::showError(e.what());
        return 1;
    }
    return 0;
}
