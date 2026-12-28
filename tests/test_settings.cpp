// The settings file: what is written comes back, and no damage to the file does any harm.
#include "check.h"
#include "game/Settings.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

namespace fs = std::filesystem;

const fs::path& folder()
{
    static const fs::path path = fs::temp_directory_path() / "seatrain_test_settings";
    return path;
}

Settings read(const std::string& text)
{
    const std::string path = (folder() / "settings.txt").string();
    std::ofstream(path, std::ios::binary) << text;
    return loadSettings(path);
}

bool same(const Settings& a, const Settings& b)
{
    return a.quality == b.quality && a.style == b.style && a.dynamicResolution == b.dynamicResolution && a.masterVolume == b.masterVolume && a.musicVolume == b.musicVolume
        && a.effectsVolume == b.effectsVolume && a.mouseSpeed == b.mouseSpeed && a.lightning == b.lightning && a.fullscreen == b.fullscreen && a.hints == b.hints;
}

void testRoundTrip()
{
    const std::string path = (folder() / "round_trip.txt").string();
    CHECK(same(loadSettings(path), Settings{})); // the file does not exist yet
    Settings changed; // nothing has its default
    changed.quality = Quality::Low;
    changed.style = ArtStyle::Woodblock;
    changed.dynamicResolution = !changed.dynamicResolution;
    changed.masterVolume = 0.35f;
    changed.musicVolume = 0.0f;
    changed.effectsVolume = 0.15f;
    changed.mouseSpeed = 1.7f;
    changed.lightning = !changed.lightning;
    changed.fullscreen = !changed.fullscreen;
    changed.hints = !changed.hints;
    CHECK(saveSettings(changed, path));
    CHECK(same(loadSettings(path), changed));
    CHECK(saveSettings(Settings{}, path)); // replaces the file
    CHECK(same(loadSettings(path), Settings{}));
}

// A file without a level tells the title page to look for one, and does so until there is an answer.
void testWhoHasChosen()
{
    using By = Settings::ChosenBy;
    CHECK(Settings{}.qualityBy == By::Player && loadSettings("").qualityBy == By::Player); // pictures and benchmarks never measure
    CHECK(read("").qualityBy == By::Nobody && read("volume 0.5\nquality Best\n").qualityBy == By::Nobody);
    CHECK(read("quality High\n").qualityBy == By::Player);

    const std::string path = (folder() / "choice.txt").string();
    Settings s = loadSettings(path);
    CHECK(s.qualityBy == By::Nobody);
    s.masterVolume = 0.25f;
    CHECK(saveSettings(s, path));
    s = loadSettings(path);
    CHECK(s.qualityBy == By::Nobody && s.masterVolume == 0.25f);
    s.quality = Quality::Medium;
    s.qualityBy = By::Computer;
    CHECK(saveSettings(s, path));
    s = loadSettings(path);
    CHECK(s.qualityBy == By::Player && s.quality == Quality::Medium);
}

void testLines()
{
    // In any order, with any white space; the last word on a setting counts.
    const Settings s = read("  mouse_speed\t0.5  \r\nquality Medium\r\n\r\nvolume 0.25\nhints off\nvolume 0.75\nlightning off");
    CHECK(s.mouseSpeed == 0.5f && s.quality == Quality::Medium && s.masterVolume == 0.75f && !s.hints && !s.lightning);
    CHECK(s.musicVolume == Settings{}.musicVolume && s.fullscreen == Settings{}.fullscreen);

    CHECK(s.style == ArtStyle::Comic && read("style Realistic").style == ArtStyle::Realistic && read("style Pencil").style == ArtStyle::Pencil);
    CHECK(read("style Oil").style == ArtStyle::Comic && read("style 2").style == ArtStyle::Comic);

    // Out of range: the nearest value that is allowed.
    const Settings wide = read("volume 7\nmusic -3\neffects 1.0001\nmouse_speed 1000\n");
    CHECK(wide.masterVolume == 1.0f && wide.musicVolume == 0.0f && wide.effectsVolume == 1.0f && wide.mouseSpeed == Settings::kFastestMouse);
    CHECK(read("mouse_speed 0").mouseSpeed == Settings::kSlowestMouse && read("mouse_speed -1").mouseSpeed == Settings::kSlowestMouse);
}

void testDamage()
{
    // Lines without sense change nothing, and the good ones between them still count.
    const Settings s = read("quality Best\nquality\nvolume\nvolume loud\nmusic nan\neffects inf\nmouse_speed 1e99\nfull_screen 1\nlightning yes\n"
                            "gravity on\n# a comment\n\xff\xfe\x01\nmusic 0.1\nhints OFF\n");
    Settings expected;
    expected.musicVolume = 0.1f;
    CHECK(same(s, expected));
    CHECK(same(read(""), Settings{}));
    CHECK(same(read(std::string(300000, '\0')), Settings{}));
    CHECK(same(read(std::string(300000, '\n') + "volume 0.1\n"), Settings{})); // not a file of ours
    CHECK(same(read(std::string(300000, 'x')), Settings{}));

    // No path, a folder that is missing, a folder in the place of the file.
    for (const std::string& bad : {std::string(), (folder() / "missing" / "settings.txt").string(), folder().string()}) {
        CHECK(same(loadSettings(bad), Settings{}));
        CHECK(!saveSettings(Settings{}, bad));
    }
}

} // namespace

int main()
{
    fs::remove_all(folder());
    fs::create_directories(folder());
    testRoundTrip();
    testWhoHasChosen();
    testLines();
    testDamage();
    fs::remove_all(folder());
    return 0;
}
