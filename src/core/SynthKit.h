#pragma once

// Building blocks shared by the effects (Synth.cpp) and the music (SynthMusic.cpp).

#include "core/Rng.h"
#include "core/Synth.h"

#include <algorithm>
#include <cmath>

namespace synth {

constexpr float kPi = 3.14159265f;
constexpr float kRate = static_cast<float>(kSampleRate);

inline int toFrames(float seconds) { return static_cast<int>(seconds * kRate + 0.5f); }
inline Buffer silence(float seconds) { return Buffer(static_cast<std::size_t>(toFrames(seconds)), 0.0f); }
inline float timeOf(std::size_t frame) { return static_cast<float>(frame) / kRate; }
inline float noise(Rng& rng) { return rng.uniform() * 2.0f - 1.0f; }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// Linear rise over attack seconds, then exponential decay.
inline float strike(float t, float attack, float decay)
{
    if (t < 0.0f)
        return 0.0f;
    return t < attack ? t / attack : std::exp(-(t - attack) / decay);
}
// Held note: smooth rise, sustain, smooth fall that ends at length.
inline float hold(float t, float attack, float length, float release)
{
    return smooth(t / attack) * smooth((length - t) / release);
}
inline float midiToHz(float note) { return 440.0f * std::exp2((note - 69.0f) / 12.0f); }

// Straight up to the knee, then bends towards 0.95 without ever reaching it.
inline float softClip(float x)
{
    constexpr float kKnee = 0.6f;
    constexpr float kRoom = 0.35f;
    const float size = std::abs(x);
    if (size <= kKnee)
        return x;
    return std::copysign(kKnee + kRoom * std::tanh((size - kKnee) / kRoom), x);
}

struct Phase { // 0..1
    float value = 0.0f;
    float step(float hz)
    {
        value += hz / kRate;
        if (value >= 1.0f || value < 0.0f)
            value -= std::floor(value);
        return value;
    }
    float sine(float hz) { return std::sin(2.0f * kPi * step(hz)); }
    float saw(float hz) // band-limited with a polynomial step
    {
        const float dt = hz / kRate;
        const float p = step(hz);
        float y = 2.0f * p - 1.0f;
        if (p < dt) {
            const float x = p / dt;
            y -= x + x - x * x - 1.0f;
        } else if (p > 1.0f - dt) {
            const float x = (p - 1.0f) / dt;
            y -= x * x + x + x + 1.0f;
        }
        return y;
    }
};

struct OnePole {
    float state = 0.0f;
    static float coefficient(float hz) { return 1.0f - std::exp(-2.0f * kPi * hz / kRate); }
    float low(float x, float a) { return state += a * (x - state); }
    float high(float x, float a) { return x - low(x, a); }
};

struct Filter { // state variable filter, stable while its frequency moves
    float s1 = 0.0f;
    float s2 = 0.0f;
    struct Out {
        float low, band, high; // band has unit gain at the centre
    };
    Out step(float x, float hz, float q)
    {
        const float g = std::tan(kPi * std::min(hz / kRate, 0.45f));
        const float k = 1.0f / q;
        const float high = (x - (g + k) * s1 - s2) / (1.0f + g * (g + k));
        const float band = g * high + s1;
        const float low = g * band + s2;
        s1 = g * high + band;
        s2 = g * band + low;
        return {low, band * k, high};
    }
};

// Turns a buffer with a tail beyond `length` into a loop by fading that tail over the start.
inline void foldLoop(Buffer& buffer, std::size_t length)
{
    const std::size_t fade = buffer.size() - length;
    for (std::size_t i = 0; i < fade; ++i) {
        const float angle = 0.5f * kPi * static_cast<float>(i) / static_cast<float>(fade);
        buffer[i] = buffer[i] * std::sin(angle) + buffer[length + i] * std::cos(angle);
    }
    buffer.resize(length);
}

// Loudest 50 ms, ignoring the deep bass that small speakers barely play.
inline float loudness(const Buffer& buffer)
{
    const float a = OnePole::coefficient(120.0f);
    const std::size_t window = static_cast<std::size_t>(toFrames(0.05f));
    OnePole filter;
    float loudest = 0.0f;
    double sum = 0.0;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float x = filter.high(buffer[i], a);
        sum += static_cast<double>(x) * x;
        if ((i + 1) % window == 0 || i + 1 == buffer.size()) {
            loudest = std::max(loudest, static_cast<float>(std::sqrt(sum / static_cast<double>(window))));
            sum = 0.0;
        }
    }
    return loudest;
}

inline void setLoudness(Buffer& buffer, float target)
{
    const float gain = target / std::max(loudness(buffer), 1e-6f);
    for (float& x : buffer)
        x = softClip(x * gain);
}

// Removes DC and rumble, levels the sound and makes sure that it ends at silence.
inline void finish(Buffer& buffer, float target)
{
    const float a = OnePole::coefficient(28.0f);
    OnePole filter;
    for (float& x : buffer)
        x = filter.high(x, a);
    setLoudness(buffer, target);
    const std::size_t in = static_cast<std::size_t>(toFrames(0.001f));
    const std::size_t out = buffer.size() / 6;
    for (std::size_t i = 0; i < in; ++i)
        buffer[i] *= static_cast<float>(i) / static_cast<float>(in);
    for (std::size_t i = 0; i < out; ++i)
        buffer[buffer.size() - 1 - i] *= smooth(static_cast<float>(i) / static_cast<float>(out));
}

} // namespace synth
