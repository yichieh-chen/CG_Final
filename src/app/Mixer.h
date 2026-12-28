#pragma once

#include "app/SoundTable.h"

#include <glm/glm.hpp>

#include <array>
#include <atomic>
#include <cstddef>

// Changes that the mixer picks up at the start of its next block.
struct SoundCommand {
    enum class Type { Play, PlayAt, Listener } type = Type::Play;
    Sound sound = Sound::Gunshot;
    float volume = 0.0f;
    float pitch = 1.0f;
    glm::vec3 position{0.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};
};

// Lock-free, for one producer (game) and one consumer (mixer).
class SoundCommandQueue {
public:
    void push(const SoundCommand& command); // dropped when the mixer has stalled
    bool pop(SoundCommand& command);

private:
    std::array<SoundCommand, 256> m_items;
    std::atomic<std::size_t> m_head{0};
    std::atomic<std::size_t> m_tail{0};
};

// The side of the audio thread: adds up voices, loops and music group by group, lets the quiet groups give way
// to the loud ones and keeps the peaks in check. After loading, only the mixing thread touches the plain members;
// it neither waits nor allocates.
class Mixer {
public:
    // A sound that never stops, wide in stereo.
    struct Loop {
        synth::Buffer buffer;
        std::atomic<float> level{0.0f};
        float gain = 0.0f; // follows the level
        std::size_t cursor = 0;
    };
    struct Track {
        synth::Music music;
        float gain = 1.0f; // brings it to the level of the table
        std::atomic<bool> ready{false};
        float fade = 0.0f;
        std::size_t cursor = 0;
    };

    std::array<synth::Buffer, soundtable::kSoundCount> sounds;
    std::array<Track, soundtable::kTrackCount> tracks;
    std::array<Loop, soundtable::kLoopCount> loops;
    synth::TrainSound train;

    SoundCommandQueue commands;
    std::atomic<int> music{-1}; // index into tracks, or -1
    std::atomic<bool> paused{false};
    std::atomic<float> masterVolume{0.0f};
    std::atomic<float> musicVolume{0.0f};
    std::atomic<float> effectsVolume{0.0f};
    std::atomic<float> trainSpeed{0.0f};
    std::atomic<float> trainX{0.0f}, trainY{0.0f}, trainZ{0.0f};

    std::atomic<int> audibleVoices{0};
    std::array<std::atomic<float>, soundtable::kGroupCount> shares; // what giving way leaves of each group

    Mixer();
    void render(float* stereo, int frames);

private:
    static constexpr int kBlock = synth::Limiter::kBlock;
    static constexpr std::size_t kVoiceSlots = 40; // more than the groups allow, for those that fade out
    using Block = std::array<float, static_cast<std::size_t>(kBlock) * 2>; // interleaved stereo

    struct Listener {
        glm::vec3 position{0.0f};
        glm::vec3 right{1.0f, 0.0f, 0.0f};
    };
    struct Placement {
        float left, right;
        float air; // low-pass coefficient: distance swallows the treble
    };
    struct Voice {
        bool active = false;
        bool stopping = false;
        bool positioned = false;
        bool waits = true; // in a pause
        Sound sound = Sound::Gunshot;
        float volume = 0.0f;
        float pitch = 1.0f;
        double cursor = 0.0;
        glm::vec3 position{0.0f};
        float left = 0.0f; // gains reached at the end of the last block
        float right = 0.0f;
        float filtered = 0.0f;
    };

    Placement place(const glm::vec3& position, float reach) const;
    Placement place(const Voice& voice) const;
    const synth::Buffer& bufferOf(Sound sound) const { return sounds[static_cast<std::size_t>(sound)]; }
    Block& bus(SoundGroup group) { return m_buses[static_cast<std::size_t>(group)]; }
    float worth(const Voice& voice) const;
    void start(const SoundCommand& command);
    void mixBlock();
    void mixVoice(Voice& voice);
    void mixTrain();
    void mixLoop(Loop& loop);
    void chooseTrack();
    void mixMusic();
    void balance();

    Block m_block{};
    int m_used = kBlock;
    std::array<Block, soundtable::kGroupCount> m_buses{};
    std::array<float, soundtable::kGroupCount> m_loud{}; // 0..1
    std::array<float, soundtable::kGroupCount> m_gains{};
    Listener m_listener;
    std::array<Voice, kVoiceSlots> m_voices;
    float m_running = 1.0f; // 0 in a pause
    float m_trainLeft = 0.0f;
    float m_trainRight = 0.0f;
    float m_trainFiltered = 0.0f;
    int m_track = -1;
    synth::Limiter m_limiter;
};
