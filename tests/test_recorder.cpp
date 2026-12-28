// The recorder without a window: a small program counts its steps, paints them and makes some noise.
#include "app/Audio.h"
#include "app/Recorder.h"
#include "check.h"

#include <algorithm>
#include <csignal>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

const fs::path kFolder = fs::temp_directory_path() / "seatrain_test_recorder";

std::string read(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    CHECK(file.good());
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::uint32_t number(const std::string& bytes, size_t at, int count)
{
    std::uint32_t value = 0;
    for (int i = 0; i < count; ++i)
        value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + static_cast<size_t>(i)])) << (8 * i);
    return value;
}

// Its picture and its sound depend on nothing but the number of steps.
struct Counter {
    int steps = 0;
    std::vector<int> drawnAt; // steps
    int interruptAt = -1;     // Ctrl+C while the picture of this step is drawn
    int dependentUntil = 0;   // until this step, a picture depends on the ones before it

    Recorder::Program program()
    {
        Recorder::Program program;
        program.step = [this] { ++steps; };
        program.sound = [this](float* stereo, int samples) {
            for (int i = 0; i < samples; ++i) {
                const int at = (steps - 1) * samples + i;
                stereo[2 * i] = static_cast<float>(at % 30011) / 30011.0f;
                stereo[2 * i + 1] = -stereo[2 * i];
            }
        };
        program.draw = [this] {
            drawnAt.push_back(steps);
            if (steps == interruptAt)
                std::raise(SIGINT);
            Picture picture{32, 16, std::vector<unsigned char>(3 * 32 * 16)};
            for (size_t i = 0; i < picture.rgb.size(); ++i)
                picture.rgb[i] = static_cast<unsigned char>(3 * steps + static_cast<int>(i / 96) * 8);
            return picture;
        };
        program.dependentSteps = [this] { return std::max(dependentUntil - steps, 0); };
        return program;
    }
};

RecordOptions optionsFor(const std::string& folder, int fps, int first = 0, int last = 1'000'000)
{
    RecordOptions options;
    options.folder = (kFolder / folder).string();
    options.width = 32;
    options.height = 16;
    options.fps = fps;
    options.firstPicture = first;
    options.lastPicture = last;
    return options;
}

// The samples of a WAV file, after a look at its header.
std::string checkedSamples(const fs::path& path, std::int64_t samples)
{
    const std::string wav = read(path);
    const auto size = static_cast<std::uint32_t>(4 * samples);
    CHECK(wav.size() == 44 + static_cast<size_t>(size));
    CHECK(wav.substr(0, 4) == "RIFF" && number(wav, 4, 4) == 36 + size && wav.substr(8, 8) == "WAVEfmt ");
    CHECK(number(wav, 16, 4) == 16 && number(wav, 20, 2) == 1 && number(wav, 22, 2) == 2); // plain numbers, stereo
    CHECK(number(wav, 24, 4) == 48000 && number(wav, 28, 4) == 192000 && number(wav, 32, 2) == 4 && number(wav, 34, 2) == 16);
    CHECK(wav.substr(36, 4) == "data" && number(wav, 40, 4) == size);
    return wav.substr(44);
}

void testCounts()
{
    for (const int fps : {30, 60}) {
        const Recorder tour(optionsFor("none", fps), 10170); // 169.5 seconds
        CHECK(tour.pictures() == 10170 / (60 / fps));
        CHECK(tour.samples() == 8136000 && tour.samples() * fps == static_cast<std::int64_t>(tour.pictures()) * 48000);
        CHECK(tour.samplesUntil(0) == 0 && tour.samplesUntil(1) == 48000 / fps);
        CHECK(Recorder(optionsFor("none", fps), 601).pictures() == 601 / (60 / fps)); // no picture after the end
    }
    bool refused = false;
    try {
        const Recorder late(optionsFor("none", 30, 300), 600);
    } catch (const std::runtime_error&) {
        refused = true;
    }
    CHECK(refused);
    CHECK(Recorder(optionsFor("none", 60), 600).movieCommand().find("-framerate 60 ") != std::string::npos);
}

void testWhole(int fps)
{
    const std::string folder = "whole" + std::to_string(fps);
    constexpr int kSteps = 121;
    const int stride = 60 / fps;
    Counter counter;
    Recorder recorder(optionsFor(folder, fps), kSteps);
    CHECK(recorder.run(counter.program()));
    CHECK(counter.steps == kSteps / stride * stride);
    CHECK(static_cast<int>(counter.drawnAt.size()) == kSteps / stride);
    for (size_t i = 0; i < counter.drawnAt.size(); ++i)
        CHECK(counter.drawnAt[i] == static_cast<int>(i + 1) * stride && fs::exists(recorder.pictureFile(static_cast<int>(i))));
    // The pictures, the sound and nothing else
    CHECK(std::distance(fs::directory_iterator(kFolder / folder), fs::directory_iterator()) == recorder.pictures() + 1);
    const std::string sound = checkedSamples(recorder.soundFile(), 800 * counter.steps);
    CHECK(number(sound, 4 * 1000, 2) == 1092);  // 32767 * 1000 / 30011
    CHECK(number(sound, 4 * 1000 + 2, 2) == 65536 - 1092);
    CHECK(number(sound, sound.size() - 4, 2) < 3); // it has faded out
}

// Several processes share the work.
void testParts()
{
    constexpr int kSteps = 120;
    std::vector<int> drawnAt;
    for (const auto& [first, last] : {std::pair(0, 12), std::pair(13, 27), std::pair(28, 59)}) {
        Counter counter;
        CHECK(Recorder(optionsFor("parts", 30, first, last), kSteps).run(counter.program()));
        CHECK(static_cast<int>(counter.drawnAt.size()) == last - first + 1);
        drawnAt.insert(drawnAt.end(), counter.drawnAt.begin(), counter.drawnAt.end());
        CHECK(fs::exists(kFolder / "parts" / "sound.wav")); // the whole one, from the first process
    }
    CHECK(drawnAt.size() == 60 && std::is_sorted(drawnAt.begin(), drawnAt.end()) && std::adjacent_find(drawnAt.begin(), drawnAt.end()) == drawnAt.end());
    for (const fs::directory_entry& entry : fs::directory_iterator(kFolder / "whole30"))
        CHECK(read(entry.path()) == read(kFolder / "parts" / entry.path().filename()));

    // A program that can begin at every seventh step, here in the middle of picture 10
    Counter late;
    Recorder::Program program = late.program();
    program.skip = [&late](int step) {
        late.steps = step / 7 * 7;
        return late.steps;
    };
    Recorder recorder(optionsFor("late", 30, 13, 27), kSteps);
    CHECK(recorder.run(program));
    CHECK(late.steps == 56 && late.drawnAt.size() == 15);
    for (int picture = 13; picture <= 27; ++picture)
        CHECK(read(recorder.pictureFile(picture)) == read(kFolder / "whole30" / fs::path(recorder.pictureFile(picture)).filename()));

    // Pictures that belong together: the ones before are drawn too, but not saved.
    Counter counter;
    counter.dependentUntil = 60;
    CHECK(Recorder(optionsFor("tail", 60, 40, 80), 100).run(counter.program()));
    CHECK(counter.drawnAt.front() == 1 && counter.drawnAt.back() == 81 && counter.drawnAt.size() == 81);
    CHECK(!fs::exists(kFolder / "tail" / "000039.jpg") && fs::exists(kFolder / "tail" / "000040.jpg") && !fs::exists(kFolder / "tail" / "sound.wav"));
}

void testInterruption()
{
    constexpr int kSteps = 120;
    Counter first;
    first.interruptAt = 50;
    CHECK(!Recorder(optionsFor("stopped", 30), kSteps).run(first.program()));
    CHECK(first.drawnAt.back() == 50);
    CHECK(fs::exists(kFolder / "stopped" / "000024.jpg") && !fs::exists(kFolder / "stopped" / "000025.jpg"));
    CHECK(!fs::exists(kFolder / "stopped" / "sound.wav")); // half of it would look like a whole one
    fs::remove(kFolder / "stopped" / "000007.jpg");

    Counter second;
    RecordOptions options = optionsFor("stopped", 30);
    options.resume = true;
    CHECK(Recorder(options, kSteps).run(second.program()));
    CHECK(second.drawnAt.size() == 36 && second.drawnAt.front() == 16 && second.drawnAt[1] == 52);
    for (const fs::directory_entry& entry : fs::directory_iterator(kFolder / "whole30"))
        CHECK(read(entry.path()) == read(kFolder / "stopped" / entry.path().filename()));
}

void testStill()
{
    Counter counter;
    RecordOptions options;
    options.still = (kFolder / "still.png").string();
    CHECK(Recorder(options, 45).run(counter.program()));
    CHECK(counter.drawnAt == std::vector<int>{45});
    const std::string png = read(options.still);
    CHECK(png.substr(1, 3) == "PNG" && png[19] == 32 && png[23] == 16);

    bool refused = false;
    options.still = (kFolder / "still.png" / "below_a_file.png").string();
    try {
        Recorder(options, 45).run(Counter().program());
    } catch (const std::runtime_error&) {
        refused = true;
    }
    CHECK(refused);
}

// The mix of the game: a part of it is the same as that part of the whole.
void testSoundOfPart()
{
    constexpr int kSteps = 600;
    Audio audios[2] = {Audio(Audio::Output::Offline), Audio(Audio::Output::Offline)};
    std::string sounds[2];
    for (int k = 0; k < 2; ++k) {
        Audio& audio = audios[k];
        audio.waitUntilLoaded();
        int step = 0;
        Recorder::Program program;
        program.step = [&] {
            const float t = static_cast<float>(step) / 60.0f;
            audio.setListener({0.0f, 5.0f, 10.0f * t}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f});
            audio.setTrain({20.0f - 5.0f * t, 0.0f, 0.0f}, 25.0f);
            audio.setSea(0.6f);
            audio.setMusic(t < 3.0f ? Audio::Music::Calm : Audio::Music::Battle);
            if (step % 37 == 0)
                audio.playAt(step % 74 ? Sound::Splash : Sound::Explosion, {30.0f - 10.0f * t, 0.0f, 5.0f});
            ++step;
        };
        program.sound = [&](float* stereo, int samples) { audio.render(stereo, samples); };
        RecordOptions options = k == 0 ? optionsFor("sound", 60) : optionsFor("sound", 60, 200, 449);
        options.soundOnly = true;
        Recorder recorder(options, kSteps);
        CHECK(recorder.run(program));
        sounds[k] = checkedSamples(recorder.soundFile(), k == 0 ? 480000 : 200000);
    }
    CHECK(std::any_of(sounds[1].begin(), sounds[1].end(), [](char c) { return c != 0; }));
    CHECK(sounds[0].compare(4 * 160000, 4 * 200000, sounds[1]) == 0);
}

} // namespace

int main()
{
    fs::remove_all(kFolder);
    fs::create_directories(kFolder);
    testCounts();
    testWhole(30);
    testWhole(60);
    testParts();
    testInterruption();
    testStill();
    testSoundOfPart();
    fs::remove_all(kFolder);
    return 0;
}
