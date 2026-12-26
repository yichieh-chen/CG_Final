#include "core/SynthKit.h"

namespace synth {
namespace {

// A drop closes a bubble of air in the water, which rings higher and higher while it gets smaller.
// What does not fit at the end continues at the start, as in a loop.
void addBubble(Buffer& buffer, float start, float hz, float length, float gain)
{
    const std::size_t first = static_cast<std::size_t>(toFrames(start));
    Phase phase;
    for (std::size_t i = 0; i < static_cast<std::size_t>(toFrames(length)); ++i) {
        const float t = timeOf(i);
        buffer[(first + i) % buffer.size()] += gain * hold(t, 0.003f, length, 0.6f * length) * phase.sine(hz * (1.0f + 9.0f * t));
    }
}

// Air that is sucked under comes up again in a string of bubbles, each a little higher than the last.
void addGulp(Buffer& buffer, Rng& rng, float start, float gain)
{
    float hz = rng.range(130.0f, 330.0f);
    const int count = 3 + static_cast<int>(rng.uniform() * 5.0f);
    for (int i = 0; i < count; ++i) {
        const float length = rng.range(0.07f, 0.13f);
        addBubble(buffer, start, hz, length, gain * rng.range(0.6f, 1.0f));
        start += rng.range(0.05f, 0.09f);
        hz *= rng.range(1.02f, 1.16f);
    }
}

} // namespace

// A wet flick, then the flutter of the wings, whose beat slows down as the fish begins to glide.
Buffer fishLeap()
{
    constexpr float kFlutterAt = 0.045f;
    Buffer buffer = silence(0.44f);
    Rng rng(41);
    Filter slap;
    Filter skin;
    Phase drop;
    Phase beat;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float x = noise(rng);
        const float flick = 1.5f * strike(t, 0.002f, 0.022f) * slap.step(x, 900.0f + 26000.0f * t, 1.1f).band
            + 0.7f * strike(t, 0.004f, 0.03f) * drop.sine(260.0f + 9000.0f * t);
        const float since = t - kFlutterAt;
        const float stroke = beat.step(24.0f + 14.0f * std::exp(-t / 0.12f));
        const float puff = std::exp(-stroke / 0.22f) * smooth(stroke / 0.06f); // each beat pushes the air once
        const float wings = since > 0.0f ? smooth(since / 0.03f) * std::exp(-since / 0.16f) * puff : 0.0f;
        buffer[i] = flick + 2.0f * wings * skin.step(x, 2300.0f - 1500.0f * stroke, 1.4f).band;
    }
    finish(buffer, 0.16f);
    return buffer;
}

// A wet cannon shot: the thump, a throat full of ink that opens with a gulp, and drops that fall back.
// Then the bomb whistles away, and the tone falls while the bomb climbs and gets slower.
Buffer inkBomb()
{
    constexpr float kLength = 1.05f;
    Buffer buffer = silence(kLength);
    Rng rng(42);
    Phase thump;
    Phase voice;
    Phase tone;
    Phase octave;
    Phase tumble;
    Filter blast;
    Filter throat;
    Filter spray;
    Filter air;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float x = noise(rng);
        const float shot = 1.1f * strike(t, 0.002f, 0.09f) * thump.sine(50.0f + 150.0f * std::exp(-t / 0.035f))
            + 1.8f * strike(t, 0.001f, 0.045f) * blast.step(x, 320.0f + 2800.0f * std::exp(-t / 0.018f), 0.7f).low;
        const float gulp = 1.5f * strike(t, 0.015f, 0.06f) * throat.step(x + 0.9f * voice.saw(92.0f), 240.0f + 1500.0f * smooth(t / 0.12f), 5.0f).band
            + 0.6f * strike(t - 0.015f, 0.02f, 0.075f) * spray.step(x, 3800.0f - 9000.0f * std::min(t, 0.25f), 0.7f).band;
        const float hz = (480.0f + 1900.0f * std::exp(-t / 0.62f)) * (1.0f + 0.012f * tumble.sine(12.0f));
        const float whistle = 0.24f * tone.sine(hz) + 0.05f * octave.sine(2.0f * hz) + 0.7f * air.step(x, hz, 9.0f).band;
        buffer[i] = std::tanh(1.5f * (shot + gulp)) + whistle * smooth((t - 0.07f) / 0.1f) * smooth((kLength - t) / 0.6f);
    }
    for (int i = 0; i < 16; ++i) {
        const float start = 0.06f + 0.5f * rng.uniform() * rng.uniform();
        addBubble(buffer, start, rng.range(380.0f, 1250.0f), rng.range(0.04f, 0.09f), 0.3f * rng.range(0.4f, 1.0f) * std::exp(-start / 0.3f));
    }
    finish(buffer, 0.2f);
    return buffer;
}

// The sea caves in: a roar that sinks into the depth while it turns faster and faster, with gulps of air.
Buffer whirlpool()
{
    constexpr float kLength = 3.0f;
    Buffer buffer = silence(kLength);
    Rng rng(43);
    Filter rush;
    Filter hollow;
    Filter depth;
    Phase turn;
    Phase moan;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float x = noise(rng);
        const float gust = turn.sine(1.4f + 0.9f * t);
        const float hz = (240.0f + 1500.0f * std::exp(-t / 0.7f)) * (1.0f + 0.22f * gust);
        const float swell = smooth(t / 0.9f) * smooth((kLength - t) / 1.4f);
        buffer[i] = swell * ((1.0f + 0.35f * gust) * rush.step(x, hz, 1.3f).band + 0.8f * hollow.step(x, 0.4f * hz, 4.0f).band
                             + 1.6f * depth.step(x, 90.0f, 0.8f).low + 0.22f * moan.sine(74.0f - 9.0f * t + 4.0f * gust));
    }
    for (int i = 0; i < 7; ++i)
        addGulp(buffer, rng, 0.5f + 0.24f * static_cast<float>(i), 0.35f - 0.03f * static_cast<float>(i));
    finish(buffer, 0.15f);
    return buffer;
}

// It turns as long as it is open: the arms pass one after the other, the throat hums, and it gurgles.
Buffer whirl()
{
    constexpr float kLength = 8.0f;
    Buffer buffer = silence(kLength + 1.0f);
    Rng rng(44);
    Filter rush;
    Filter hollow;
    Filter depth;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float turn = 2.0f * kPi * timeOf(i) / kLength; // whole cycles per loop
        const float arm = std::sin(9.0f * turn);
        const float slow = std::sin(2.0f * turn + 1.0f);
        const float x = noise(rng);
        buffer[i] = (0.75f + 0.25f * arm) * rush.step(x, 430.0f + 150.0f * arm + 60.0f * slow, 1.1f).band
            + (0.9f - 0.3f * arm) * hollow.step(x, 165.0f + 30.0f * slow, 5.0f).band + 1.3f * depth.step(x, 80.0f, 0.8f).low;
    }
    foldLoop(buffer, static_cast<std::size_t>(toFrames(kLength)));
    for (int i = 0; i < 20; ++i)
        addGulp(buffer, rng, kLength * (static_cast<float>(i) + 0.7f * rng.uniform()) / 20.0f, rng.range(0.12f, 0.35f));
    setLoudness(buffer, 0.085f);
    return buffer;
}

// Tons of water that tumble over and over: a rumble one feels more than hears, and foam that hisses on top of each turn.
Buffer roller()
{
    constexpr float kLength = 6.0f;
    Buffer buffer = silence(kLength + 1.0f);
    Rng rng(45);
    Filter depth;
    Filter body;
    Filter foam;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float turn = 2.0f * kPi * timeOf(i) / kLength; // whole cycles per loop
        const float tumble = 0.6f * std::sin(8.0f * turn) + 0.4f * std::sin(13.0f * turn + 1.0f);
        const float over = std::max(0.6f * std::sin(8.0f * turn - 1.1f) + 0.4f * std::sin(13.0f * turn - 0.1f), 0.0f); // follows it
        const float x = noise(rng);
        buffer[i] = (2.2f + 0.5f * tumble) * depth.step(x, 62.0f, 0.9f).low + (0.8f + 0.35f * tumble) * body.step(x, 230.0f + 70.0f * tumble, 0.8f).band
            + (0.10f + 0.22f * over) * foam.step(x, 2100.0f + 900.0f * over, 0.7f).band;
    }
    foldLoop(buffer, static_cast<std::size_t>(toFrames(kLength)));
    for (int i = 0; i < 16; ++i)
        addGulp(buffer, rng, kLength * (static_cast<float>(i) + 0.7f * rng.uniform()) / 16.0f, rng.range(0.06f, 0.18f));
    setLoudness(buffer, 0.085f);
    return buffer;
}

// A rush of air that carries a run of bells up over two octaves; the last three stay as a chord.
Buffer powerUp()
{
    constexpr float kLength = 1.25f;
    constexpr float kBetween = 0.058f;
    constexpr float kNotes[] = {74.0f, 78.0f, 81.0f, 86.0f, 90.0f, 93.0f, 98.0f}; // D major, as pickup()
    Buffer buffer = silence(kLength);
    int index = 0;
    for (const float note : kNotes) {
        const std::size_t first = static_cast<std::size_t>(toFrames(kBetween * static_cast<float>(index)));
        const float decay = index++ < 4 ? 0.1f : 0.34f;
        const float hz = midiToHz(note);
        Phase bell;
        Phase octave;
        Phase tremble;
        for (std::size_t i = first; i < buffer.size(); ++i) {
            const float t = timeOf(i - first);
            const float shake = 1.0f - 0.35f * smooth(t / 0.2f) * (0.5f + 0.5f * tremble.sine(9.0f));
            buffer[i] += 0.5f * shake * (strike(t, 0.002f, decay) * bell.sine(hz) + 0.4f * strike(t, 0.001f, 0.4f * decay) * octave.sine(2.0f * hz));
        }
    }
    Rng rng(43);
    Filter air;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        buffer[i] += 0.9f * hold(t, 0.25f, 0.55f, 0.25f) * air.step(noise(rng), 500.0f * std::exp2(7.5f * std::min(t, 0.55f)), 2.2f).band;
    }
    finish(buffer, 0.19f);
    return buffer;
}

// Three blasts so close together that they are one, deeper than the ordinary shot, and the hum of the bullets that part.
Buffer fanShot()
{
    Buffer buffer = silence(0.34f);
    Rng rng(44);
    Phase thump;
    Phase hum;
    Phase second;
    Filter blast;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        float shot = 0.0f;
        for (int k = 0; k < 3; ++k)
            shot += (1.0f - 0.2f * static_cast<float>(k)) * strike(t - 0.011f * static_cast<float>(k), 0.0008f, 0.012f);
        const float hz = 420.0f + 900.0f * std::exp(-t / 0.06f);
        const float y = 1.1f * strike(t, 0.001f, 0.045f) * thump.sine(58.0f + 130.0f * std::exp(-t / 0.02f))
            + 1.6f * shot * blast.step(noise(rng), 600.0f + 5200.0f * std::exp(-t / 0.02f), 0.8f).low
            + 0.28f * strike(t, 0.004f, 0.07f) * (hum.sine(hz) + 0.7f * second.sine(1.5f * hz));
        buffer[i] = std::tanh(1.6f * y);
    }
    finish(buffer, 0.18f);
    return buffer;
}

} // namespace synth
