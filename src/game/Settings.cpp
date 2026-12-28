#include "game/Settings.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace {

// Names every setting once, for reading and for writing.
template <class AnySettings, class Visit> void forEachSetting(AnySettings& s, const Visit& visit)
{
    visit("quality", s.quality, s.qualityBy);
    visit("style", s.style);
    visit("dynamic_resolution", s.dynamicResolution);
    visit("full_screen", s.fullscreen);
    visit("volume", s.masterVolume, 0.0f, 1.0f);
    visit("music", s.musicVolume, 0.0f, 1.0f);
    visit("effects", s.effectsVolume, 0.0f, 1.0f);
    visit("mouse_speed", s.mouseSpeed, Settings::kSlowestMouse, Settings::kFastestMouse);
    visit("lightning", s.lightning);
    visit("hints", s.hints);
}

struct Writer {
    std::ostream& out;

    void operator()(const char* name, Quality value, Settings::ChosenBy by) const
    {
        if (by != Settings::ChosenBy::Nobody) // or the next start would not look for the best one any more
            out << name << ' ' << qualityName(value) << '\n';
    }
    void operator()(const char* name, ArtStyle value) const { out << name << ' ' << artStyleName(value) << '\n'; }
    void operator()(const char* name, bool value) const { out << name << (value ? " on\n" : " off\n"); }
    void operator()(const char* name, float value, float, float) const { out << name << ' ' << value << '\n'; }
};

// Takes over the value of one line.
struct Reader {
    const std::string& name;
    const std::string& value;

    void operator()(const char* wanted, Quality& result, Settings::ChosenBy& by) const
    {
        for (int i = 0; i < kQualityCount; ++i) {
            if (name != wanted || value != qualityName(static_cast<Quality>(i)))
                continue;
            result = static_cast<Quality>(i);
            by = Settings::ChosenBy::Player;
        }
    }
    void operator()(const char* wanted, ArtStyle& result) const
    {
        for (int i = 0; i < kArtStyleCount; ++i)
            if (name == wanted && value == artStyleName(static_cast<ArtStyle>(i)))
                result = static_cast<ArtStyle>(i);
    }
    void operator()(const char* wanted, bool& result) const
    {
        if (name == wanted && (value == "on" || value == "off"))
            result = value == "on";
    }
    void operator()(const char* wanted, float& result, float lowest, float highest) const
    {
        std::istringstream number(value);
        float x = 0.0f;
        if (name == wanted && number >> x && std::isfinite(x))
            result = std::clamp(x, lowest, highest);
    }
};

} // namespace

Settings loadSettings(const std::string& path)
{
    Settings settings;
    if (path.empty())
        return settings;
    settings.qualityBy = Settings::ChosenBy::Nobody;
    std::ifstream file(path);
    std::string line;
    for (int lines = 0; lines < 100 && std::getline(file, line); ++lines) {
        std::istringstream words(line);
        std::string name;
        std::string value;
        if (words >> name >> value)
            forEachSetting(settings, Reader{name, value});
    }
    return settings;
}

bool saveSettings(const Settings& settings, const std::string& path)
{
    std::ofstream file(path, std::ios::trunc);
    forEachSetting(settings, Writer{file});
    file.flush();
    return file.good();
}
