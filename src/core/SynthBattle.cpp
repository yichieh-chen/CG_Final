#include "core/SynthKit.h"

namespace synth {
namespace {

// A drop closes a bubble of air in the water, which rings higher and higher while it gets smaller.
void addBubble(Buffer& buffer, float start, float hz, float length, float gain)
{
    const std::size_t first = static_cast<std::size_t>(toFrames(start));
    const std::size_t end = std::min(buffer.size(), first + static_cast<std::size_t>(toFrames(length)));
    Phase phase;
    for (std::size_t i = first; i < end; ++i) {
        const float t = timeOf(i - first);
        buffer[i] += gain * hold(t, 0.003f, length, 0.6f * length) * phase.sine(hz * (1.0f + 9.0f * t));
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

Buffer whirlpool()
{
    return splash();
}

Buffer powerUp()
{
    return pickup();
}

} // namespace synth
