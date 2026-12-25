#include "core/SynthKit.h"

#include <initializer_list>

namespace synth {
namespace {

// Loudest 50 ms, ignoring the deep bass that small speakers barely play.
float loudness(const Buffer& buffer)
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

void setLoudness(Buffer& buffer, float target)
{
    const float gain = target / std::max(loudness(buffer), 1e-6f);
    for (float& x : buffer)
        x = softClip(x * gain);
}

// Removes DC and rumble, levels the sound and makes sure that it ends at silence.
void finish(Buffer& buffer, float target)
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

struct Mode {
    float ratio, gain, decay;
};

// Struck object: a sum of decaying sines. bend > 0 lets the pitch settle down after the hit.
void addStruck(Buffer& buffer, float start, float hz, float gain, std::initializer_list<Mode> modes, float bend = 0.0f)
{
    const std::size_t first = static_cast<std::size_t>(toFrames(start));
    for (const Mode& mode : modes) {
        Phase phase;
        const std::size_t end = std::min(buffer.size(), first + static_cast<std::size_t>(toFrames(mode.decay * 7.0f)));
        const float fall = std::exp(-1.0f / (mode.decay * kRate));
        float level = gain * mode.gain;
        for (std::size_t i = first; i < end; ++i) {
            const float t = timeOf(i - first);
            const float attack = std::min(t / 0.0008f, 1.0f);
            buffer[i] += attack * level * phase.sine(hz * mode.ratio * (1.0f + bend * std::exp(-t / 0.05f)));
            level *= fall;
        }
    }
}

// Burst of noise through a band-pass filter.
void addPuff(Buffer& buffer, Rng& rng, float start, float hz, float q, float gain, float attack, float decay)
{
    const std::size_t first = static_cast<std::size_t>(toFrames(start));
    const std::size_t end = std::min(buffer.size(), first + static_cast<std::size_t>(toFrames(attack + decay * 7.0f)));
    Filter filter;
    for (std::size_t i = first; i < end; ++i)
        buffer[i] += gain * strike(timeOf(i - first), attack, decay) * filter.step(noise(rng), hz, q).band;
}

Buffer chuff(std::uint32_t seed)
{
    Buffer buffer = silence(0.3f);
    Rng rng(seed);
    Filter body;
    Filter hiss;
    Phase thump;
    const float tone = rng.range(0.9f, 1.1f);
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float x = noise(rng);
        buffer[i] = 1.6f * strike(t, 0.012f, 0.055f) * body.step(x, tone * (320.0f + 500.0f * std::exp(-t / 0.05f)), 1.1f).band
            + 0.35f * strike(t, 0.02f, 0.04f) * hiss.step(x, 2300.0f * tone, 0.8f).band
            + 0.5f * strike(t, 0.006f, 0.045f) * thump.sine(62.0f + 40.0f * std::exp(-t / 0.03f));
    }
    finish(buffer, 0.1f);
    return buffer;
}

Buffer railJoint()
{
    Buffer buffer = silence(0.2f);
    Rng rng(77);
    addStruck(buffer, 0.0f, 190.0f, 0.8f, {{1.0f, 1.0f, 0.03f}, {2.3f, 0.6f, 0.02f}}, 0.3f);
    addStruck(buffer, 0.0f, 1150.0f, 0.12f, {{1.0f, 1.0f, 0.03f}, {1.83f, 0.7f, 0.02f}});
    addPuff(buffer, rng, 0.0f, 900.0f, 0.8f, 0.6f, 0.001f, 0.012f);
    finish(buffer, 0.06f);
    return buffer;
}

Buffer rollingNoise()
{
    const std::size_t length = static_cast<std::size_t>(toFrames(2.0f));
    Buffer buffer = silence(2.4f);
    Rng rng(5);
    Filter low;
    Filter mid;
    for (float& out : buffer) {
        const float x = noise(rng);
        out = low.step(x, 130.0f, 0.9f).band + 0.35f * mid.step(x, 620.0f, 1.2f).band;
    }
    foldLoop(buffer, length);
    setLoudness(buffer, 0.03f);
    return buffer;
}

} // namespace

Buffer gunshot()
{
    Buffer buffer = silence(0.3f);
    Rng rng(1);
    Phase thump;
    Filter blast;
    OnePole crack;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float x = noise(rng);
        const float y = 0.9f * strike(t, 0.001f, 0.03f) * thump.sine(75.0f + 160.0f * std::exp(-t / 0.018f))
            + 2.4f * strike(t, 0.0008f, 0.028f) * blast.step(x, 700.0f + 4200.0f * std::exp(-t / 0.012f), 0.7f).low
            + 0.7f * strike(t, 0.0005f, 0.004f) * crack.high(x, OnePole::coefficient(1800.0f));
        buffer[i] = std::tanh(1.7f * y);
    }
    addStruck(buffer, 0.022f, 1650.0f, 0.1f, {{1.0f, 1.0f, 0.012f}, {1.47f, 0.6f, 0.009f}}); // the bolt
    finish(buffer, 0.18f);
    return buffer;
}

Buffer explosion()
{
    Buffer buffer = silence(1.9f);
    Rng rng(2);
    Phase sub;
    Filter blast;
    OnePole rumble;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float x = noise(rng);
        const float churn = 1.0f + 2.5f * rumble.low(noise(rng), OnePole::coefficient(14.0f)) * 6.0f;
        const float y = 0.6f * strike(t, 0.004f, 0.2f) * sub.sine(34.0f + 70.0f * std::exp(-t / 0.09f))
            + 2.4f * strike(t, 0.003f, 0.36f) * churn * blast.step(x, 300.0f + 4200.0f * std::exp(-t / 0.13f), 0.7f).low;
        buffer[i] = std::tanh(1.5f * y);
    }
    for (int i = 0; i < 26; ++i) { // debris
        const float t = 0.12f + 1.1f * rng.uniform() * rng.uniform() + 0.2f * rng.uniform();
        addPuff(buffer, rng, t, rng.range(700.0f, 2600.0f), 3.0f, 0.55f * std::exp(-t / 0.5f), 0.001f, rng.range(0.006f, 0.02f));
    }
    finish(buffer, 0.3f);
    return buffer;
}

Buffer splash()
{
    Buffer buffer = silence(1.3f);
    Rng rng(3);
    Filter sheet;
    Filter spray;
    Phase plunge;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float x = noise(rng);
        const float crest = smooth(t / 0.12f);
        buffer[i] = 1.2f * strike(t, 0.012f, 0.2f) * sheet.step(x, mix(500.0f, 1300.0f, crest) * std::exp(-t / 1.2f), 0.8f).band
            + 0.45f * strike(t - 0.05f, 0.1f, 0.2f) * spray.step(x, 3600.0f - 1500.0f * t, 0.7f).band
            + 0.5f * strike(t, 0.004f, 0.07f) * plunge.sine(60.0f + 90.0f * std::exp(-t / 0.05f));
    }
    for (int i = 0; i < 34; ++i) { // rising chirps of closing air bubbles
        const float start = 0.08f + 0.85f * rng.uniform();
        const float hz = rng.range(450.0f, 1500.0f);
        const float length = rng.range(0.02f, 0.05f);
        const float gain = 0.16f * rng.range(0.4f, 1.0f) * std::exp(-start / 0.5f);
        const std::size_t first = static_cast<std::size_t>(toFrames(start));
        const std::size_t count = static_cast<std::size_t>(toFrames(length * 2.0f));
        Phase phase;
        for (std::size_t n = 0; n < count && first + n < buffer.size(); ++n) {
            const float t = timeOf(n);
            buffer[first + n] += gain * hold(t, 0.003f, 2.0f * length, length) * phase.sine(hz * (1.0f + 9.0f * t));
        }
    }
    finish(buffer, 0.15f);
    return buffer;
}

Buffer pickup()
{
    Buffer buffer = silence(1.0f);
    constexpr float kNotes[] = {86.0f, 90.0f, 93.0f, 98.0f}; // D major
    float start = 0.0f;
    for (float note : kNotes) {
        addStruck(buffer, start, midiToHz(note), 0.5f, {{1.0f, 1.0f, 0.16f}, {2.0f, 0.3f, 0.09f}, {3.01f, 0.12f, 0.05f}});
        start += 0.065f;
    }
    finish(buffer, 0.13f);
    return buffer;
}

Buffer monsterHurt()
{
    Buffer buffer = silence(0.5f);
    Rng rng(6);
    Phase voice;
    Phase second;
    Phase rough;
    Filter throat;
    Filter mouth;
    Filter breath;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float hz = 150.0f + 260.0f * std::exp(-t / 0.12f) * smooth(t / 0.03f);
        const float growl = 0.65f + 0.35f * rough.sine(47.0f);
        const float x = growl * (voice.saw(hz) + 0.6f * second.saw(hz * 1.49f)) + 0.35f * noise(rng);
        const float y = throat.step(x, 750.0f - 500.0f * t, 3.0f).band + 0.6f * mouth.step(x, 1500.0f - 900.0f * t, 4.0f).band
            + 0.15f * breath.step(x, 3000.0f, 1.0f).band;
        buffer[i] = std::tanh(1.6f * y) * hold(t, 0.012f, 0.5f, 0.32f);
    }
    finish(buffer, 0.2f);
    return buffer;
}

// A falling cry that breaks up into retro blips, like the picture breaks into pixels.
Buffer monsterDown()
{
    Buffer buffer = silence(1.6f);
    Rng rng(7);
    Phase voice;
    Phase second;
    Phase wobble;
    Filter throat;
    Filter mouth;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float hz = (60.0f + 300.0f * std::exp(-t / 0.3f)) * (1.0f + 0.07f * wobble.sine(9.0f));
        const float x = voice.saw(hz) + 0.6f * second.saw(hz * 1.51f) + 0.3f * noise(rng);
        const float y = throat.step(x, 300.0f + 500.0f * std::exp(-t / 0.3f), 3.0f).band
            + 0.5f * mouth.step(x, 700.0f + 900.0f * std::exp(-t / 0.3f), 4.0f).band;
        buffer[i] = 0.8f * std::tanh(1.6f * y) * hold(t, 0.015f, 0.95f, 0.6f);
    }
    for (int i = 0; i < 30; ++i) {
        const float progress = static_cast<float>(i) / 30.0f;
        const float start = 0.3f + 1.05f * progress + 0.02f * rng.uniform();
        const float hz = midiToHz(93.0f - 34.0f * progress + std::floor(rng.range(-5.0f, 6.0f)));
        const float gain = 0.2f * (1.0f - progress) + 0.03f;
        const std::size_t first = static_cast<std::size_t>(toFrames(start));
        const std::size_t count = static_cast<std::size_t>(toFrames(0.055f));
        Phase phase;
        for (std::size_t n = 0; n < count && first + n < buffer.size(); ++n) {
            phase.step(hz);
            const float a = 2.0f * kPi * phase.value;
            const float square = std::sin(a) + std::sin(3.0f * a) / 3.0f + std::sin(5.0f * a) / 5.0f;
            buffer[first + n] += gain * hold(timeOf(n), 0.002f, 0.055f, 0.03f) * square;
        }
    }
    finish(buffer, 0.2f);
    return buffer;
}

// Three chimes in A minor, one short toot and one long.
Buffer whistle()
{
    Buffer buffer = silence(2.1f);
    Rng rng(8);
    constexpr float kChimes[] = {440.0f, 523.25f, 659.26f};
    Phase tone[3];
    Phase octave[3];
    Phase vibrato;
    Filter air;
    Filter hiss;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float level = t < 0.42f ? hold(t, 0.05f, 0.36f, 0.1f) : hold(t - 0.46f, 0.07f, 1.6f, 0.45f);
        const float bend = (0.92f + 0.08f * smooth(level * 1.3f)) * (1.0f + 0.004f * vibrato.sine(5.5f));
        float y = 0.0f;
        for (int k = 0; k < 3; ++k) {
            const float hz = kChimes[k] * bend * (1.0f + 0.002f * static_cast<float>(k));
            y += 0.33f * tone[k].sine(hz) + 0.09f * octave[k].sine(hz * 2.0f);
        }
        const float x = noise(rng);
        y += 0.35f * air.step(x, 1050.0f * bend, 2.5f).band + 0.12f * hiss.step(x, 3800.0f, 0.8f).band;
        buffer[i] = y * level;
    }
    finish(buffer, 0.17f);
    return buffer;
}

Buffer bossRoar()
{
    constexpr float kLength = 2.8f;
    Buffer buffer = silence(kLength);
    Rng rng(9);
    Phase voice[3];
    Phase sub;
    Phase rough;
    Filter formants[3];
    Filter breath;
    OnePole wander;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float open = smooth(t / 0.5f) * smooth((kLength - t) / 1.4f); // jaw
        const float drift = 1.0f + 1.4f * wander.low(noise(rng), OnePole::coefficient(9.0f));
        const float hz = (48.0f + 42.0f * open) * drift;
        const float growl = 0.6f + 0.4f * rough.sine(27.0f * drift);
        float x = 0.5f * noise(rng);
        x += voice[0].saw(hz) + 0.8f * voice[1].saw(hz * 1.013f) + 0.6f * voice[2].saw(hz * 1.498f);
        x *= growl;
        const float y = 1.2f * formants[0].step(x, mix(240.0f, 620.0f, open), 2.5f).band
            + 0.8f * formants[1].step(x, mix(700.0f, 1150.0f, open), 3.5f).band
            + 0.35f * formants[2].step(x, 2400.0f, 3.0f).band
            + 0.4f * open * breath.step(noise(rng), 1700.0f, 0.7f).band + 0.2f * sub.sine(hz * 0.5f + 14.0f);
        buffer[i] = std::tanh(1.5f * y) * hold(t, 0.09f, kLength, 1.2f);
    }
    finish(buffer, 0.24f);
    return buffer;
}

Buffer trackBreak()
{
    Buffer buffer = silence(1.8f);
    Rng rng(10);
    addStruck(buffer, 0.0f, 70.0f, 0.5f, {{1.0f, 1.0f, 0.12f}, {1.7f, 0.5f, 0.07f}}, 0.8f);
    addPuff(buffer, rng, 0.0f, 700.0f, 0.6f, 1.4f, 0.001f, 0.05f);
    for (int i = 0; i < 22; ++i) { // splitting timber
        const float start = i < 8 ? 0.025f * static_cast<float>(i) * rng.range(0.8f, 1.2f) : rng.range(0.2f, 0.95f);
        const float gain = std::exp(-start / 0.45f);
        const float hz = rng.range(260.0f, 900.0f);
        addStruck(buffer, start, hz, 0.4f * gain, {{1.0f, 1.0f, 0.022f}, {2.4f, 0.7f, 0.012f}, {4.3f, 0.35f, 0.007f}}, 0.15f);
        addPuff(buffer, rng, start, rng.range(1200.0f, 2800.0f), 1.2f, 1.9f * gain, 0.0006f, rng.range(0.004f, 0.014f));
    }
    // Rails tearing apart and ringing.
    addStruck(buffer, 0.05f, 287.0f, 0.3f, {{1.0f, 1.0f, 0.3f}, {2.21f, 0.6f, 0.24f}, {3.87f, 0.4f, 0.16f}, {6.1f, 0.2f, 0.09f}}, 0.25f);
    addStruck(buffer, 0.31f, 402.0f, 0.2f, {{1.0f, 1.0f, 0.28f}, {2.31f, 0.6f, 0.2f}, {4.05f, 0.35f, 0.12f}}, -0.12f);
    finish(buffer, 0.26f);
    return buffer;
}

Buffer trackRepair()
{
    Buffer buffer = silence(1.9f);
    Rng rng(11);
    for (int i = 0; i < 3; ++i) {
        const float start = 0.17f * static_cast<float>(i);
        const float gain = 0.75f + 0.12f * static_cast<float>(i);
        addPuff(buffer, rng, start, 2200.0f, 0.8f, 0.6f * gain, 0.0005f, 0.006f);
        addStruck(buffer, start, 830.0f, 0.5f * gain, {{1.0f, 1.0f, 0.06f}, {1.52f, 0.6f, 0.045f}, {2.71f, 0.45f, 0.035f}, {4.1f, 0.2f, 0.02f}});
        addStruck(buffer, start, 180.0f, 0.4f * gain, {{1.0f, 1.0f, 0.03f}}, 0.5f);
    }
    constexpr float kChord[] = {74.0f, 78.0f, 81.0f, 86.0f}; // D major
    float start = 0.52f;
    for (float note : kChord) {
        addStruck(buffer, start, midiToHz(note), 0.33f, {{1.0f, 1.0f, 0.38f}, {2.0f, 0.4f, 0.2f}, {3.0f, 0.15f, 0.1f}, {4.02f, 0.08f, 0.06f}});
        start += 0.085f;
    }
    finish(buffer, 0.19f);
    return buffer;
}

Buffer sea()
{
    constexpr float kLength = 12.0f;
    Buffer buffer = silence(kLength + 1.5f);
    Rng rng(12);
    Filter swell;
    Filter wash;
    Filter wind;
    Filter whine;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float turn = 2.0f * kPi * timeOf(i) / kLength; // whole cycles per loop
        const float x = noise(rng);
        const float wave = 0.5f + 0.5f * std::sin(2.0f * turn);
        const float wave2 = 0.5f + 0.5f * std::sin(3.0f * turn + 1.7f);
        const float gust = 0.5f + 0.3f * std::sin(turn + 0.6f) + 0.2f * std::sin(5.0f * turn);
        buffer[i] = (0.5f + 0.5f * wave) * swell.step(x, 170.0f + 120.0f * wave, 0.6f).band
            + (0.12f + 0.45f * wave * wave * wave) * wash.step(x, 900.0f + 700.0f * wave2, 0.6f).band
            + 0.3f * gust * wind.step(x, 420.0f + 160.0f * gust, 2.0f).band
            + 0.07f * gust * gust * whine.step(x, 900.0f + 300.0f * gust, 8.0f).band;
    }
    foldLoop(buffer, static_cast<std::size_t>(toFrames(kLength)));
    setLoudness(buffer, 0.07f);
    return buffer;
}

TrainSound::TrainSound() : m_joint(railJoint()), m_rolling(rollingNoise())
{
    for (std::uint32_t i = 0; i < 4; ++i)
        m_chuffs.push_back(chuff(20 + i));
}

float TrainSound::chuffsPerSecond(float speed)
{
    return speed / (4.0f + 0.06f * speed); // real wheels at top speed would blur into a buzz
}

void TrainSound::trigger(const Buffer& sample, float gain)
{
    Shot* slot = &m_shots[0];
    for (Shot& shot : m_shots) {
        if (!shot.sample) {
            slot = &shot;
            break;
        }
        if (shot.cursor > slot->cursor)
            slot = &shot;
    }
    *slot = {&sample, 0, gain};
}

void TrainSound::render(float* mono, int frames)
{
    constexpr float kJointSpacing = 11.5f; // one car, so that every car hits a joint together
    constexpr float kWheelSpacing = 3.0f;
    constexpr float kIdleSpeed = 0.3f;
    const float ease = OnePole::coefficient(2.0f);
    for (int i = 0; i < frames; ++i) {
        m_speed += ease * (m_targetSpeed - m_speed);
        const float effort = std::min(m_speed / 20.0f, 1.0f);
        if (m_speed > kIdleSpeed) {
            m_chuffPhase += chuffsPerSecond(m_speed) / kRate;
            if (m_chuffPhase >= 1.0f) {
                m_chuffPhase -= 1.0f;
                const float accent = m_chuffCount % 4 == 0 ? 1.0f : 0.78f;
                trigger(m_chuffs[static_cast<std::size_t>(m_chuffCount % 4)], accent * mix(0.45f, 1.0f, effort));
                m_chuffCount = (m_chuffCount + 1) % 4;
            }
            m_distance += m_speed / kRate;
            if (!m_secondWheel && m_distance >= kWheelSpacing) {
                m_secondWheel = true;
                trigger(m_joint, 0.7f * effort);
            }
            if (m_distance >= kJointSpacing) {
                m_distance -= kJointSpacing;
                m_secondWheel = false;
                trigger(m_joint, effort);
            }
        }
        float y = std::min(m_speed / 40.0f, 1.2f) * m_rolling[static_cast<std::size_t>(m_rollingCursor)];
        m_rollingCursor = (m_rollingCursor + 1) % static_cast<int>(m_rolling.size());
        for (Shot& shot : m_shots) {
            if (!shot.sample)
                continue;
            y += shot.gain * (*shot.sample)[static_cast<std::size_t>(shot.cursor)];
            if (++shot.cursor == static_cast<int>(shot.sample->size()))
                shot.sample = nullptr;
        }
        mono[i] = y;
    }
}

void Limiter::process(float* stereo)
{
    constexpr float kRelease = 0.012f; // per block: about a quarter of a second from half gain
    float peak = 0.0f;
    for (int i = 0; i < kBlock * 2; ++i)
        peak = std::max(peak, std::abs(stereo[i]));
    const float need = peak > kCeiling ? kCeiling / peak : 1.0f;
    // Both ends of the ramp satisfy the delayed block, so every sample in between does too.
    const float target = std::min({m_delayedNeed, need, m_gain + kRelease});
    for (int i = 0; i < kBlock * 2; ++i) {
        const float t = static_cast<float>(i / 2 + 1) / static_cast<float>(kBlock);
        const float out = m_delayed[i] * mix(m_gain, target, t);
        m_delayed[i] = stereo[i];
        stereo[i] = out;
    }
    m_gain = target;
    m_delayedNeed = need;
}

} // namespace synth
