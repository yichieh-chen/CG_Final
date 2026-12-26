#pragma once

#include <glm/glm.hpp>

#include <memory>

enum class Sound {
    Gunshot, Explosion, Splash, Pickup, MonsterHurt, MonsterDown, Whistle, BossRoar, TrackBreak, TrackRepair, Win, Lose,
    Thunder, FishLeap, InkBomb, Whirlpool, PowerUp, FanShot,
    WeakHit, // rings when the weak spot of the boss is hit
    Count
};

// Sounds that belong together. The balance between them is in app/SoundTable.
enum class SoundGroup { Music, Ambience, Train, Gun, Creatures, Interface, Count };

// Synthesised sounds and music; needs no audio files. When the machine has no
// audio device every call is silently ignored, so callers never have to check.
// Synthesis and device start-up run on a worker thread: effects can be heard a
// fraction of a second after construction, music as soon as its track is done.
// All member functions belong to the game thread.
class Audio {
public:
    enum class Output {
        Device,  // the default speakers
        Null,    // miniaudio's null backend: runs in real time, plays nothing (tests)
        Offline, // no device; the caller pulls the mix with render() (tests, recordings)
        Nowhere, // nobody listens, so no sound is even made
    };
    explicit Audio(Output output = Output::Device);
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    static constexpr float kMasterVolume = 0.8f; // where the sliders are when nobody has touched them
    static constexpr float kMusicVolume = 0.5f;
    static constexpr float kEffectsVolume = 1.0f;
    float masterVolume = kMasterVolume;
    float musicVolume = kMusicVolume;
    float effectsVolume = kEffectsVolume; // everything but the music
    bool muted = false; // drops new sounds, for time that is skipped

    void setListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up);
    void play(Sound sound, float volume = 1.0f);                       // not positioned
    void playAt(Sound sound, const glm::vec3& position, float volume = 1.0f);

    // Looping layers, called every frame. speed is in units per second.
    void setTrain(const glm::vec3& position, float speed);
    void setSea(float level);                                          // 0..1
    void setRain(float level);                                         // 0..1
    void setWhirlpool(float level);                                    // 0..1
    void setBigWave(float level);                                      // 0..1
    enum class Music { None, Calm, Battle, Boss };
    void setMusic(Music music);                                        // changes on the next beat
    void setPaused(bool paused);                                       // the world waits in silence, the music goes on quietly

    bool available() const;            // effects are loaded and there is an output
    void waitUntilLoaded();            // blocks until the worker has finished
    int activeVoices() const;          // one-shot sounds that are audible now
    float groupShare(SoundGroup group) const; // 1, or less while the group gives way to a louder one
    void render(float* stereo, int frames); // Offline only: interleaved, 48 kHz

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
