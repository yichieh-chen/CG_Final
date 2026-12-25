#pragma once

#include <glm/glm.hpp>

#include <memory>

enum class Sound { Cannon, Explosion, Splash, Pickup, MonsterHurt, MonsterDown, Whistle, BossRoar, TrackBreak, TrackRepair, Win, Lose, Count };

// Synthesised sounds and music; needs no audio files. When the machine has no
// audio device every call is silently ignored, so callers never have to check.
class Audio {
public:
    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    float masterVolume = 0.8f;
    float musicVolume = 0.5f;

    void setListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up);
    void play(Sound sound, float volume = 1.0f);                       // not positioned
    void playAt(Sound sound, const glm::vec3& position, float volume = 1.0f);

    // Looping layers, called every frame. speed is in units per second.
    void setTrain(const glm::vec3& position, float speed);
    void setSea(float level);                                          // 0..1
    enum class Music { None, Calm, Battle, Boss };
    void setMusic(Music music);                                        // crossfades

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
