#include "app/SoundTable.h"

namespace soundtable {

namespace {

using G = SoundGroup;

constexpr SoundTraits kSounds[] = {
    // group, level, voices, priority, spread of pitch and of level, reach
    {synth::gunshot, G::Gun, -11.0f, 5, 1.0f, 0.05f, 1.0f, 60.0f},
    {synth::explosion, G::Creatures, -7.5f, 4, 1.5f, 0.08f, 1.0f, 80.0f},
    {synth::splash, G::Creatures, -11.0f, 5, 0.6f, 0.12f, 1.5f, 50.0f},
    {synth::pickup, G::Interface, -14.0f, 4, 2.0f, 0.0f, 0.0f, 90.0f}, // stays in tune with the music
    {synth::monsterHurt, G::Creatures, -14.0f, 3, 1.0f, 0.10f, 1.0f, 70.0f},
    {synth::monsterDown, G::Creatures, -13.0f, 3, 1.5f, 0.06f, 0.0f, 80.0f},
    {synth::whistle, G::Interface, -16.0f, 2, 3.0f, 0.01f, 0.0f, 90.0f},
    {synth::bossRoar, G::Creatures, -12.0f, 2, 5.0f, 0.05f, 0.5f, 150.0f},
    {synth::trackBreak, G::Creatures, -10.5f, 2, 4.0f, 0.04f, 0.0f, 120.0f},
    {synth::trackRepair, G::Interface, -11.0f, 2, 4.0f, 0.0f, 0.0f, 120.0f},
    {synth::win, G::Interface, -13.0f, 1, 20.0f, 0.0f, 0.0f, 100.0f},
    {synth::lose, G::Interface, -13.0f, 1, 20.0f, 0.0f, 0.0f, 100.0f},
    {synth::thunder, G::Ambience, -6.5f, 2, 4.0f, 0.15f, 1.0f, 200.0f},
    {synth::fishLeap, G::Creatures, -13.0f, 4, 0.8f, 0.10f, 1.0f, 60.0f},
    {synth::inkBomb, G::Creatures, -10.5f, 4, 1.5f, 0.08f, 1.0f, 100.0f},
    {synth::whirlpool, G::Creatures, -11.5f, 2, 3.0f, 0.03f, 0.0f, 100.0f},
    {synth::powerUp, G::Interface, -13.5f, 2, 4.0f, 0.0f, 0.0f, 120.0f},
    {synth::fanShot, G::Gun, -10.5f, 5, 1.0f, 0.05f, 1.0f, 60.0f},
    {synth::weakHit, G::Interface, -14.5f, 3, 2.0f, 0.01f, 1.0f, 150.0f},
};
static_assert(sizeof(kSounds) / sizeof(kSounds[0]) == kSoundCount, "one entry per sound");

constexpr LoopTraits kLoops[] = {
    {synth::sea, -14.5f},
    {synth::rain, -16.0f},
    {synth::whirl, -11.5f},
    {synth::roller, -9.5f},
};
static_assert(sizeof(kLoops) / sizeof(kLoops[0]) == kLoopCount, "one entry per loop");

constexpr GroupTraits kGroups[] = {
    // voices, left in a pause, loud at; gives way to music, ambience, train, gun, creatures, interface
    {0, 0.4f, 0.04f, {0.0f, 0.0f, 0.0f, 4.0f, 8.0f, 5.0f}}, // Music
    {2, 0.3f, 1.0f, {7.0f, 0.0f, 0.0f, 9.0f, 11.0f, 8.0f}}, // Ambience
    {2, 0.0f, 1.0f, {7.0f, 0.0f, 0.0f, 9.0f, 11.0f, 8.0f}}, // Train
    {6, 1.0f, 0.1f, {0.0f, 0.0f, 0.0f, 0.0f, 5.0f, 0.0f}},  // Gun
    {12, 1.0f, 0.2f, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}}, // Creatures
    {8, 1.0f, 0.1f, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},  // Interface
};
static_assert(sizeof(kGroups) / sizeof(kGroups[0]) == kGroupCount, "one entry per group");

} // namespace

const SoundTraits& of(Sound sound) { return kSounds[static_cast<std::size_t>(sound)]; }
const LoopTraits& of(Loop loop) { return kLoops[static_cast<std::size_t>(loop)]; }
const GroupTraits& of(SoundGroup group) { return kGroups[static_cast<std::size_t>(group)]; }

} // namespace soundtable
