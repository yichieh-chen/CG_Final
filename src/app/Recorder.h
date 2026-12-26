#pragma once

#include "core/Synth.h"

#include <cstdint>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

// Turns a run of the program into numbered pictures and one sound file, from which ffmpeg makes a
// video. The simulation waits for every picture, so none is dropped, however slow the computer is.

struct RecordOptions {
    std::string folder;
    int width = 1920;
    int height = 1080;
    int fps = 60;                   // or 30: two steps of the simulation for each picture
    float seconds = 0.0f;           // 0 = the whole tour, or a minute of anything else
    int firstPicture = 0;           // only from here
    int lastPicture = 1'000'000'000; // to here, so that several processes can share the work
    bool soundOnly = false;
    bool resume = false;            // keep the pictures that are there already
    bool png = false;               // instead of JPG
    std::string movie;              // calls ffmpeg at the end to make this file; empty: only says how
    std::string still;              // no video: save the last picture in this file
};

// The process with the first picture saves the whole sound, whatever part of the pictures it draws.
inline bool savesSound(const RecordOptions& options)
{
    return options.still.empty() && (options.soundOnly || options.firstPicture == 0);
}

struct Picture {
    int width = 0;
    int height = 0;
    std::vector<unsigned char> rgb; // the bottom row first, as OpenGL reads it
};
// As JPG or PNG, by the end of the name. Throws with a clear reason when that is not possible.
void savePicture(const Picture& picture, const std::string& path);

// 16 bit, stereo. Its length has to be known at the beginning.
class WavFile {
public:
    WavFile(const std::string& path, std::int64_t samples);
    ~WavFile();
    WavFile(const WavFile&) = delete;
    WavFile& operator=(const WavFile&) = delete;

    void write(const float* stereo, int samples);
    void close(); // throws when the disk was full

private:
    std::string m_path;
    std::ofstream m_file;
};

class Recorder {
public:
    static constexpr int kStepsPerSecond = 60;
    static constexpr int kSamplesPerStep = synth::kSampleRate / kStepsPerSecond;

    // What the recorder needs from the program.
    struct Program {
        std::function<void()> step;                            // of the simulation
        std::function<void(float* stereo, int samples)> sound; // of that step
        std::function<Picture()> draw;
        // For so many steps from now on, a picture also depends on the ones before it.
        std::function<int()> dependentSteps = [] { return 0; };
        // Begins as close before this step as it can without simulating; returns how many it leaves out.
        std::function<int(int step)> skip = [](int) { return 0; };
    };

    Recorder(RecordOptions options, int steps); // of the whole recording
    bool run(const Program& program);           // false when the user has stopped it

    int pictures() const { return m_pictures; } // of the whole recording
    int stepsPerPicture() const { return kStepsPerSecond / m_options.fps; }
    std::int64_t samples() const { return samplesUntil(m_pictures); }
    std::int64_t samplesUntil(int picture) const; // from the start of the recording
    std::string pictureFile(int picture) const;
    std::string soundFile() const;
    std::string movieCommand() const; // for ffmpeg

private:
    bool isWanted(int picture) const; // from this process
    bool isSoundOfPart() const;
    void prepareFolder() const;
    void showProgress(int done, int wanted, double seconds) const;
    void finish(int done, double seconds) const;
    int missingPictures() const;

    RecordOptions m_options;
    int m_pictures = 0;
};
