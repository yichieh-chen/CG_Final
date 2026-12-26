#pragma once

#include <cstdint>
#include <vector>

// Sound synthesis only: no files, no audio device. Everything is deterministic.
namespace synth {

constexpr int kSampleRate = 48000;

using Buffer = std::vector<float>; // mono

// One-shot effects; they start and end at silence. How loud each is in the game is decided in app/SoundTable.
Buffer gunshot(); // one round of the machine gun
Buffer explosion();
Buffer splash();
Buffer pickup();
Buffer weakHit(); // rings when the weak spot of the boss is hit
Buffer monsterHurt();
Buffer monsterDown();
Buffer whistle();
Buffer bossRoar();
Buffer trackBreak();
Buffer trackRepair();
Buffer win();
Buffer lose();
Buffer thunder();
Buffer fishLeap();  // out of the water
Buffer inkBomb();   // spat out by the boss
Buffer whirlpool(); // it opens
Buffer powerUp();   // a bonus is collected
Buffer fanShot();   // one round of the machine gun with the spread shot

// Seamless loops: waves and wind, rain on the sea, and rushing water.
Buffer sea();
Buffer rain();
Buffer whirl();  // the open whirlpool
Buffer roller(); // the wall of water on its way

// Interleaved stereo, 16 bit to keep half a minute per track small. Seamless loops:
// the tails and the reverb of the last notes are already mixed into the start.
struct Music {
    std::vector<std::int16_t> samples;
    int beat = 0;          // in frames
    float loudness = 0.0f; // LUFS, all of it
    int frames() const { return static_cast<int>(samples.size() / 2); }
};
Music calmMusic();
Music battleMusic();
Music bossMusic();

// Steam exhaust beats and rail joints, timed by the distance travelled
// instead of by stretching a loop, so the timbre stays right at any speed.
class TrainSound {
public:
    TrainSound();
    void setSpeed(float unitsPerSecond) { m_targetSpeed = unitsPerSecond > 0.0f ? unitsPerSecond : 0.0f; }
    void render(float* mono, int frames); // overwrites
    static float chuffsPerSecond(float speed);

private:
    struct Shot {
        const Buffer* sample = nullptr;
        int cursor = 0;
        float gain = 0.0f;
    };
    void trigger(const Buffer& sample, float gain);

    std::vector<Buffer> m_chuffs;
    Buffer m_joint;
    Buffer m_rolling;
    Shot m_shots[8];
    float m_targetSpeed = 0.0f;
    float m_speed = 0.0f;
    float m_chuffPhase = 0.0f;
    float m_distance = 0.0f; // since the last rail joint
    bool m_secondWheel = false;
    int m_chuffCount = 0;
    int m_rollingCursor = 0;
};

// How loud a sound is to the ear, in LUFS (ITU-R BS.1770): its loudest stretch of the
// given length, or all of it when it is shorter.
float lufs(const Buffer& interleaved, int channels = 1, float seconds = 0.1f);

// Keeps the peaks of a stereo mix under a ceiling, also those between the samples. It lowers the
// gain one block ahead of them, so loud moments duck instead of distorting, and it does so softly:
// the nearer a peak comes to the ceiling, the more it is lowered. Delays by one block.
class Limiter {
public:
    static constexpr int kBlock = 128;
    static constexpr float kKnee = 0.55f; // peaks up to here are left alone
    static constexpr float kCeiling = 0.85f;
    void process(float* stereo); // kBlock frames, in place

private:
    float m_delayed[kBlock * 2] = {};
    float m_delayedNeed = 1.0f;
    float m_gain = 1.0f;
};

} // namespace synth
