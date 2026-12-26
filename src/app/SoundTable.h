#pragma once

#include "app/Audio.h"
#include "core/Synth.h"

#include <array>
#include <cstddef>

// The balance of all sounds, in one place. Levels are what the loudness meter shows (LUFS) with every slider at full;
// the sliders come at 80 % (-2 dB), the one for the music at 50 % (-6 dB more).
namespace soundtable {

constexpr std::size_t kSoundCount = static_cast<std::size_t>(Sound::Count);
constexpr std::size_t kGroupCount = static_cast<std::size_t>(SoundGroup::Count);
constexpr std::size_t kTrackCount = 3;

struct SoundTraits {
    synth::Buffer (*make)();
    SoundGroup group;
    float level;       // of its loudest tenth of a second, close by; the sound is levelled to it, however loud it was made
    int maxVoices;     // of this sound alone; the oldest gives way
    float priority;    // against giving way to others of its group
    float pitchSpread; // random, as a fraction
    float levelSpread; // random, in dB
    float reach;       // distance at which it starts to get quieter
};
const SoundTraits& of(Sound sound);

// Sounds that never stop. They fill the room, so they belong to the ambience.
enum class Loop { Sea, Rain, Whirl, Roller, Count };
struct LoopTraits {
    synth::Buffer (*make)();
    float level; // as above, when the game asks for all of it
};
const LoopTraits& of(Loop loop);
constexpr std::size_t kLoopCount = static_cast<std::size_t>(Loop::Count);

struct GroupTraits {
    int maxVoices;  // the cheapest one gives way
    float paused;   // what a pause leaves of its loops and its music; the voices wait
    float loudAt;   // root mean square from which on the group counts as loud, and the others give way completely
    std::array<float, kGroupCount> givesWay; // by how many dB while each of the groups is loud; the largest one counts
};
const GroupTraits& of(SoundGroup group);

constexpr std::array<float, kTrackCount> kMusicLevels{-12.0f, -11.5f, -12.0f}; // of the whole track: calm, battle, boss
constexpr float kTrainGain = 2.0f; // of what synth::TrainSound makes
constexpr float kTrainReach = 60.0f;

} // namespace soundtable
