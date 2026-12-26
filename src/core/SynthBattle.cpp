#include "core/SynthKit.h"

namespace synth {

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

Buffer inkBomb()
{
    return splash();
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
