#include "core/SynthKit.h"

#include <array>
#include <initializer_list>
#include <utility>

// Three original pieces in D minor, so that they crossfade into each other, and two jingles.

namespace synth {
namespace {

// ---- Instruments: each renders one note to a buffer ----

class Wavetable {
public:
    explicit Wavetable(std::initializer_list<float> harmonics)
    {
        float total = 0.0f;
        for (int i = 0; i <= kSize; ++i) {
            const float angle = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(kSize);
            float order = 1.0f;
            float y = 0.0f;
            for (float amplitude : harmonics) {
                y += amplitude * std::sin(order * angle);
                order += 1.0f;
            }
            m_values[static_cast<std::size_t>(i)] = y;
            total += y * y;
        }
        const float scale = 0.5f / std::sqrt(total / static_cast<float>(kSize));
        for (float& value : m_values)
            value *= scale;
    }
    float at(float phase) const
    {
        const float x = phase * static_cast<float>(kSize);
        const int i = std::min(static_cast<int>(x), kSize - 1);
        const std::size_t k = static_cast<std::size_t>(i);
        return mix(m_values[k], m_values[k + 1], x - static_cast<float>(i));
    }

private:
    static constexpr int kSize = 1024;
    std::array<float, kSize + 1> m_values{};
};

const Wavetable& reedTable()
{
    static const Wavetable table({1.0f, 0.65f, 0.55f, 0.3f, 0.28f, 0.16f, 0.14f, 0.08f, 0.07f, 0.04f, 0.03f});
    return table;
}
const Wavetable& sawTable()
{
    static const Wavetable table({1.0f, 0.5f, 0.333f, 0.25f, 0.2f, 0.167f, 0.143f, 0.125f, 0.111f, 0.1f, 0.091f, 0.083f, 0.077f, 0.071f, 0.067f, 0.06f});
    return table;
}
const Wavetable& bassTable()
{
    static const Wavetable table({1.0f, 0.55f, 0.3f, 0.14f, 0.07f, 0.03f});
    return table;
}

// Karplus-Strong string.
Buffer pluck(float hz, float length, float brightness)
{
    Buffer buffer = silence(length + 0.06f);
    const float period = kRate / hz - 0.5f; // the averaging filter delays by half a frame
    const int whole = static_cast<int>(period - 0.2f);
    const float fraction = period - static_cast<float>(whole);
    const float allpass = (1.0f - fraction) / (1.0f + fraction);
    const std::size_t size = static_cast<std::size_t>(whole);
    Buffer string(size);
    Rng rng(static_cast<std::uint32_t>(hz));
    OnePole pick;
    OnePole finger;
    const float a = OnePole::coefficient(brightness);
    for (float& x : string)
        x = noise(rng);
    // The string is a ring: smooth across its ends as well, or the first period clicks.
    for (float x : string)
        finger.low(pick.low(x, a), a);
    float mean = 0.0f;
    for (float& x : string) {
        x = finger.low(pick.low(x, a), a);
        mean += x / static_cast<float>(size);
    }
    float energy = 0.0f;
    for (float& x : string) {
        x -= mean;
        energy += x * x;
    }
    const float scale = 0.45f / std::sqrt(energy / static_cast<float>(size) + 1e-9f);
    for (float& x : string)
        x *= scale;

    const float loss = std::pow(0.001f, period / kRate / 2.2f); // -60 dB after 2.2 s, faster for the overtones
    float last = 0.0f;
    float passIn = 0.0f;
    float passOut = 0.0f;
    std::size_t cursor = 0;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float out = string[cursor];
        const float averaged = loss * 0.5f * (out + last);
        last = out;
        passOut = allpass * (averaged - passOut) + passIn;
        passIn = averaged;
        string[cursor] = passOut;
        cursor = cursor + 1 == size ? 0 : cursor + 1;
        const float t = timeOf(i);
        buffer[i] = out * std::min(t / 0.003f, 1.0f) * smooth((length + 0.06f - t) / 0.06f);
    }
    return buffer;
}

// Accordion: two reeds slightly apart beat against each other.
Buffer reed(float hz, float length, float attack)
{
    constexpr float kRelease = 0.09f;
    Buffer buffer = silence(length + kRelease);
    Phase a;
    Phase b;
    Phase octave;
    b.value = 0.37f;
    const float detune = 1.6f / hz; // the same beating for every pitch
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float bellows = 0.82f + 0.18f * smooth(t / 0.35f);
        buffer[i] = bellows * hold(t, attack, length + kRelease, kRelease + 0.02f)
            * (0.55f * reedTable().at(a.step(hz * (1.0f - detune))) + 0.55f * reedTable().at(b.step(hz * (1.0f + detune)))
                + 0.18f * reedTable().at(octave.step(hz * 0.5f)));
    }
    return buffer;
}

// Horn section: a filter that opens with the note.
Buffer brass(float hz, float length, float brightness)
{
    constexpr float kRelease = 0.14f;
    Buffer buffer = silence(length + kRelease);
    Phase a;
    Phase b;
    b.value = 0.61f;
    OnePole first;
    OnePole second;
    float cutoff = 0.0f;
    float pitch = hz;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float env = hold(t, 0.045f, length + kRelease, kRelease + 0.05f);
        if (i % 32 == 0) { // slow enough to be followed in steps
            cutoff = OnePole::coefficient(hz + env * brightness * (0.65f + 0.35f * std::exp(-t / 0.15f)));
            pitch = hz * (1.0f + 0.004f * smooth((t - 0.25f) / 0.3f) * std::sin(2.0f * kPi * 5.2f * t)); // vibrato
        }
        const float x = 0.6f * (sawTable().at(a.step(pitch * 0.9985f)) + sawTable().at(b.step(pitch * 1.0015f)));
        buffer[i] = 1.5f * env * second.low(first.low(x, cutoff), cutoff);
    }
    return buffer;
}

Buffer bass(float hz, float length)
{
    constexpr float kRelease = 0.05f;
    Buffer buffer = silence(length + kRelease);
    Phase phase;
    OnePole tone;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float a = std::min(0.012f + 0.12f * std::exp(-t / 0.08f), 1.0f);
        buffer[i] = tone.low(bassTable().at(phase.step(hz)), a) * (0.45f + 0.75f * std::exp(-t / 0.22f))
            * hold(t, 0.006f, length + kRelease, kRelease);
    }
    return buffer;
}

Buffer kick()
{
    Buffer buffer = silence(0.35f);
    Phase phase;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        buffer[i] = 0.9f * strike(t, 0.002f, 0.075f) * smooth((0.35f - t) / 0.1f) * phase.sine(50.0f + 120.0f * std::exp(-t / 0.022f));
    }
    return buffer;
}

Buffer snare()
{
    Buffer buffer = silence(0.3f);
    Rng rng(31);
    Phase phase;
    Filter wires;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        buffer[i] = smooth((0.3f - t) / 0.1f)
            * (0.4f * strike(t, 0.001f, 0.045f) * phase.sine(185.0f + 80.0f * std::exp(-t / 0.015f))
                + 0.8f * strike(t, 0.001f, 0.07f) * wires.step(noise(rng), 2600.0f, 0.7f).band);
    }
    return buffer;
}

Buffer shaker(float decay)
{
    Buffer buffer = silence(decay * 6.0f + 0.03f);
    Rng rng(32);
    Filter beads;
    for (std::size_t i = 0; i < buffer.size(); ++i)
        buffer[i] = 0.8f * strike(timeOf(i), 0.25f * decay, decay) * beads.step(noise(rng), 6500.0f, 1.0f).band;
    return buffer;
}

Buffer drum(float hz, float decay) // taiko, tom or frame drum
{
    const float length = decay * 6.0f;
    Buffer buffer = silence(length);
    Rng rng(33);
    Phase skin;
    Phase overtone;
    Filter slap;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float bend = 1.0f + 0.5f * std::exp(-t / 0.03f);
        buffer[i] = smooth((length - t) / decay)
            * (0.75f * strike(t, 0.002f, decay) * skin.sine(hz * bend) + 0.25f * strike(t, 0.002f, 0.4f * decay) * overtone.sine(hz * 1.59f * bend)
                + 0.45f * strike(t, 0.001f, 0.022f) * slap.step(noise(rng), 5.0f * hz, 0.7f).band);
    }
    return buffer;
}

Buffer crash()
{
    Buffer buffer = silence(1.8f);
    Rng rng(34);
    Filter low;
    Filter high;
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        const float t = timeOf(i);
        const float x = noise(rng);
        buffer[i] = smooth((1.8f - t) / 0.5f)
            * (0.4f * strike(t, 0.002f, 0.32f) * low.step(x, 3300.0f, 0.8f).band + 0.4f * strike(t, 0.002f, 0.45f) * high.step(x, 7000.0f, 0.9f).band);
    }
    return buffer;
}

// ---- Mixing ----

// A ring as long as the piece: whatever runs past the end lands on the start.
class Mixdown {
public:
    explicit Mixdown(float seconds)
        : m_frames(static_cast<std::size_t>(toFrames(seconds))), m_dry(m_frames * 2, 0.0f), m_send(m_frames, 0.0f)
    {
    }

    void add(const Buffer& note, float start, float gain, float pan = 0.0f, float send = 0.25f)
    {
        const float angle = (pan + 1.0f) * 0.25f * kPi;
        const float left = gain * std::cos(angle);
        const float right = gain * std::sin(angle);
        std::size_t at = static_cast<std::size_t>(std::max(toFrames(start), 0)) % m_frames;
        for (float x : note) {
            m_dry[2 * at] += left * x;
            m_dry[2 * at + 1] += right * x;
            m_send[at] += gain * send * x;
            at = at + 1 == m_frames ? 0 : at + 1;
        }
    }

    // Reverb and levelling. The filters run around the ring once to fill up before
    // the pass that is kept, so that the loop point has no seam.
    Buffer render(float roomSeconds, float targetRms)
    {
        addReverb(0, roomSeconds, 0);
        addReverb(1, roomSeconds, 23);
        const float a = OnePole::coefficient(32.0f);
        double sum = 0.0;
        for (std::size_t channel = 0; channel < 2; ++channel) {
            OnePole filter;
            for (std::size_t i = 0; i < m_frames; ++i)
                filter.low(m_dry[2 * i + channel], a);
            for (std::size_t i = 0; i < m_frames; ++i) {
                float& x = m_dry[2 * i + channel];
                x = filter.high(x, a);
                sum += static_cast<double>(x) * x;
            }
        }
        const float rms = static_cast<float>(std::sqrt(sum / static_cast<double>(m_dry.size())));
        for (float& x : m_dry)
            x = softClip(x * targetRms / rms);
        return std::move(m_dry);
    }

private:
    void addReverb(std::size_t channel, float seconds, std::size_t spread)
    {
        constexpr std::size_t kCombs[] = {1493, 1669, 1861, 2039};
        constexpr std::size_t kPasses[] = {557, 173};
        const float damp = OnePole::coefficient(4200.0f);
        Buffer wet(m_frames, 0.0f);
        for (std::size_t comb : kCombs) {
            Buffer line(comb + spread, 0.0f);
            const float feedback = std::pow(0.001f, static_cast<float>(line.size()) / kRate / seconds);
            OnePole filter;
            std::size_t cursor = 0;
            for (int pass = 0; pass < 2; ++pass) {
                for (std::size_t i = 0; i < m_frames; ++i) {
                    const float out = line[cursor];
                    line[cursor] = m_send[i] + feedback * filter.low(out, damp);
                    cursor = cursor + 1 == line.size() ? 0 : cursor + 1;
                    wet[i] = pass == 0 ? wet[i] : wet[i] + 0.25f * out;
                }
            }
        }
        for (std::size_t length : kPasses) {
            Buffer line(length + spread, 0.0f);
            std::size_t cursor = 0;
            // The first pass only fills the line and must leave its input alone.
            for (int pass = 0; pass < 2; ++pass) {
                for (std::size_t i = 0; i < m_frames; ++i) {
                    const float delayed = line[cursor];
                    const float in = wet[i] + 0.6f * delayed;
                    line[cursor] = in;
                    cursor = cursor + 1 == line.size() ? 0 : cursor + 1;
                    if (pass == 1)
                        wet[i] = delayed - 0.6f * in;
                }
            }
        }
        for (std::size_t i = 0; i < m_frames; ++i)
            m_dry[2 * i + channel] += wet[i];
    }

    std::size_t m_frames;
    Buffer m_dry; // interleaved stereo
    Buffer m_send;
};

Music pack(const Buffer& stereo, float beatSeconds)
{
    Music music;
    music.beat = toFrames(beatSeconds);
    music.loudness = lufs(stereo, 2, 60.0f);
    music.samples.reserve(stereo.size());
    for (float x : stereo)
        music.samples.push_back(static_cast<std::int16_t>(std::lround(x * 32767.0f)));
    return music;
}

// ---- Score helpers ----

struct Note {
    int pitch; // MIDI number, 0 is a rest
    int units;
};
struct Chord {
    int root; // pitch class, 0 = C
    int third;
};
constexpr Chord kDm{2, 3}, kGm{7, 3}, kF{5, 4}, kC{0, 4}, kBb{10, 4}, kA{9, 4}, kEb{3, 4};

float hzOf(int pitch) { return midiToHz(static_cast<float>(pitch)); }

// The copy of a pitch class that lies in [low, low + 12).
int atOrAbove(int pitchClass, int low) { return low + ((pitchClass - low) % 12 + 12) % 12; }

std::array<int, 3> voicing(const Chord& chord, int low)
{
    return {atOrAbove(chord.root, low), atOrAbove(chord.root + chord.third, low), atOrAbove(chord.root + 7, low)};
}

// Calls play(note, start unit) for every note of a melody that is not a rest.
template <class Play>
void forEachNote(const std::vector<Note>& melody, int start, Play play)
{
    for (const Note& note : melody) {
        if (note.pitch > 0)
            play(note, start);
        start += note.units;
    }
}

} // namespace

// 6/8 at 80 dotted quarters a minute, 24 bars: minor verse, lift to F major, verse again.
Music calmMusic()
{
    constexpr float kUnit = 0.25f; // an eighth
    constexpr int kBar = 6;
    constexpr int kBars = 24;
    const std::vector<Chord> chords = { // two per bar
        kDm, kDm, kDm, kDm, kC, kC, kDm, kDm, kDm, kDm, kF, kF, kGm, kA, kDm, kDm,
        kF, kF, kC, kC, kBb, kBb, kF, kF, kGm, kGm, kF, kF, kGm, kC, kA, kA,
        kDm, kDm, kDm, kDm, kC, kC, kDm, kDm, kBb, kBb, kF, kF, kGm, kA, kDm, kDm};
    const std::vector<Note> verse = {
        {69, 2}, {74, 1}, {74, 2}, {76, 1}, {77, 3}, {76, 2}, {74, 1}, {72, 2}, {76, 1}, {79, 2}, {76, 1}, {77, 2}, {76, 1}, {74, 3},
        {69, 2}, {74, 1}, {77, 2}, {79, 1}, {81, 3}, {79, 2}, {77, 1}, {79, 2}, {77, 1}, {76, 2}, {73, 1}, {74, 5}, {0, 1}};
    const std::vector<Note> lift = {
        {81, 3}, {77, 2}, {81, 1}, {79, 3}, {76, 2}, {72, 1}, {74, 2}, {77, 1}, {82, 2}, {81, 1}, {81, 3}, {77, 3},
        {82, 2}, {81, 1}, {79, 2}, {77, 1}, {81, 2}, {77, 1}, {72, 3}, {79, 2}, {81, 1}, {79, 2}, {76, 1}, {76, 3}, {73, 2}, {69, 1}};
    const std::vector<Note> last = {
        {69, 2}, {74, 1}, {74, 2}, {76, 1}, {77, 2}, {79, 1}, {77, 1}, {76, 1}, {74, 1}, {72, 2}, {76, 1}, {79, 2}, {76, 1}, {77, 2}, {76, 1}, {74, 3},
        {82, 2}, {81, 1}, {77, 2}, {74, 1}, {72, 2}, {77, 1}, {81, 3}, {79, 1}, {81, 1}, {79, 1}, {76, 2}, {73, 1},
        {74, 3}, {77, 1}, {76, 1}, {72, 1}}; // leads back to the first note

    Mixdown song(kUnit * kBar * kBars);
    Rng rng(101);
    const auto at = [&](int unit) { return kUnit * static_cast<float>(unit) + rng.range(0.0f, 0.008f); };
    const auto held = [&](int units, float share) { return kUnit * static_cast<float>(units) * share; };

    forEachNote(verse, 0, [&](const Note& n, int start) {
        song.add(pluck(hzOf(n.pitch), held(n.units, 1.0f) + 0.5f, 2800.0f), at(start), 0.75f, 0.15f, 0.4f);
        song.add(pluck(hzOf(n.pitch - 12), held(n.units, 1.0f) + 0.4f, 1800.0f), at(start), 0.35f, 0.05f, 0.3f);
    });
    forEachNote(lift, 8 * kBar, [&](const Note& n, int start) {
        song.add(reed(hzOf(n.pitch), held(n.units, 0.92f), 0.035f), at(start), 0.32f, 0.12f, 0.35f);
    });
    forEachNote(last, 16 * kBar, [&](const Note& n, int start) {
        song.add(reed(hzOf(n.pitch), held(n.units, 0.92f), 0.035f), at(start), 0.24f, -0.15f, 0.35f);
        song.add(pluck(hzOf(n.pitch), held(n.units, 1.0f) + 0.5f, 2800.0f), at(start), 0.6f, 0.25f, 0.4f);
    });

    const Buffer frame = drum(92.0f, 0.13f);
    const Buffer softShaker = shaker(0.022f);
    for (int half = 0; half < 2 * kBars; ++half) {
        const Chord& chord = chords[static_cast<std::size_t>(half)];
        const int unit = 3 * half;
        const bool sameAsBefore = half % 2 == 1 && chords[static_cast<std::size_t>(half - 1)].root == chord.root;
        const bool lifted = half >= 16 && half < 32;

        const int low = atOrAbove(sameAsBefore ? chord.root + 7 : chord.root, 38);
        song.add(bass(hzOf(low), held(2, 1.0f)), at(unit), 0.42f, 0.0f, 0.1f);
        for (int pitch : voicing(chord, 57)) {
            song.add(pluck(hzOf(pitch), 0.55f, 2200.0f), at(unit + 2), 0.3f, -0.6f, 0.3f);
            song.add(pluck(hzOf(pitch), 0.4f, 1800.0f), at(unit + 1), 0.13f, -0.6f, 0.3f);
        }
        if (!sameAsBefore) {
            const bool whole = half + 1 < 2 * kBars && half % 2 == 0 && chords[static_cast<std::size_t>(half + 1)].root == chord.root;
            for (int pitch : voicing(chord, 53))
                song.add(reed(hzOf(pitch), held(whole ? 6 : 3, 0.97f), 0.14f), at(unit), lifted ? 0.10f : 0.075f, 0.6f, 0.4f);
        }
        song.add(softShaker, at(unit), lifted ? 0.14f : 0.10f, 0.6f, 0.2f);
        song.add(softShaker, at(unit + 2), lifted ? 0.24f : 0.18f, 0.6f, 0.2f);
        if (half % 2 == 0 || lifted)
            song.add(frame, at(unit), half % 2 == 0 ? 0.42f : 0.22f, -0.1f, 0.2f);
    }
    return pack(song.render(1.5f, 0.13f), 3.0f * kUnit);
}

// 4/4 at 150, 24 bars. The bass gallops like wheels over rail joints.
Music battleMusic()
{
    constexpr float kUnit = 0.1f; // a sixteenth
    constexpr int kBar = 16;
    constexpr int kBars = 24;
    const std::vector<Chord> chords = {
        kDm, kDm, kBb, kC, kDm, kDm, kBb, kA, kGm, kDm, kC, kF, kGm, kBb, kA, kA, kDm, kDm, kBb, kC, kDm, kGm, kBb, kA};
    const std::vector<Note> theme = {
        {74, 6}, {69, 2}, {74, 4}, {77, 4}, {76, 6}, {74, 2}, {72, 4}, {69, 4}, {70, 6}, {74, 2}, {77, 4}, {74, 4}, {76, 6}, {72, 2}, {79, 8},
        {81, 6}, {77, 2}, {74, 4}, {77, 4}, {79, 6}, {77, 2}, {76, 4}, {74, 4}, {77, 6}, {74, 2}, {70, 4}, {74, 4}, {73, 4}, {76, 4}, {81, 8}};
    const std::vector<Note> bridge = {
        {82, 4}, {81, 4}, {79, 8}, {81, 4}, {77, 4}, {74, 8}, {79, 4}, {76, 4}, {72, 4}, {76, 4}, {77, 12}, {79, 2}, {81, 2},
        {82, 6}, {81, 2}, {79, 4}, {82, 4}, {82, 4}, {81, 4}, {77, 8}, {76, 4}, {77, 4}, {79, 4}, {76, 4}, {81, 8}, {73, 4}, {76, 4}};
    const std::vector<Note> finale = {
        {74, 6}, {69, 2}, {74, 4}, {77, 4}, {76, 6}, {74, 2}, {72, 4}, {69, 4}, {70, 6}, {74, 2}, {77, 4}, {82, 4}, {81, 6}, {79, 2}, {76, 8},
        {81, 6}, {77, 2}, {74, 4}, {81, 4}, {82, 6}, {81, 2}, {79, 4}, {74, 4}, {77, 4}, {79, 4}, {77, 4}, {74, 4}, {76, 4}, {73, 4}, {69, 8}};

    Mixdown song(kUnit * kBar * kBars);
    const auto at = [&](int unit) { return kUnit * static_cast<float>(unit); };

    const auto lead = [&](const Note& n, int start) {
        song.add(brass(hzOf(n.pitch), at(n.units) * 0.86f, 3400.0f), at(start), 0.38f, 0.08f, 0.3f);
        song.add(reed(hzOf(n.pitch), at(n.units) * 0.86f, 0.02f), at(start), 0.13f, -0.2f, 0.25f);
    };
    forEachNote(theme, 0, lead);
    forEachNote(bridge, 8 * kBar, lead);
    forEachNote(finale, 16 * kBar, [&](const Note& n, int start) {
        lead(n, start);
        const Chord& chord = chords[static_cast<std::size_t>(start / kBar)];
        int harmony = 0; // the nearest chord tone at least a third below
        for (int pitch : voicing(chord, n.pitch - 14))
            harmony = std::max(harmony, pitch);
        song.add(brass(hzOf(harmony), at(n.units) * 0.86f, 1800.0f), at(start), 0.19f, -0.6f, 0.3f);
    });

    const Buffer kickDrum = kick();
    const Buffer snareDrum = snare();
    const Buffer hat = shaker(0.014f);
    const Buffer cymbal = crash();
    const Buffer toms[] = {drum(175.0f, 0.1f), drum(130.0f, 0.12f), drum(95.0f, 0.15f)};
    for (int bar = 0; bar < kBars; ++bar) {
        const Chord& chord = chords[static_cast<std::size_t>(bar)];
        const int unit = bar * kBar;
        const bool bridging = bar >= 8 && bar < 16;
        const bool fill = bar % 8 == 7;

        const int low = atOrAbove(chord.root, 33);
        for (int beat = 0; beat < 4; ++beat) {
            const int u = unit + 4 * beat;
            const int turn = beat == 3 ? low + 7 : low;
            song.add(bass(hzOf(low), at(2) * 0.85f), at(u), 0.42f, 0.0f, 0.05f);
            song.add(bass(hzOf(low + 12), at(1) * 0.8f), at(u + 2), 0.34f, 0.0f, 0.05f);
            song.add(bass(hzOf(turn), at(1) * 0.8f), at(u + 3), 0.34f, 0.0f, 0.05f);

            if (!fill || beat < 2) {
                if (beat % 2 == 0)
                    song.add(kickDrum, at(u), 0.7f, 0.0f, 0.03f);
                else
                    song.add(snareDrum, at(u), 0.65f, 0.05f, 0.2f);
                if (beat == 1 || (beat == 2 && bar % 2 == 1))
                    song.add(kickDrum, at(u + 3), 0.5f, 0.0f, 0.03f);
            }
            for (int k = 0; k < 4; ++k)
                song.add(hat, at(u + k), k == 0 ? 0.28f : k == 2 ? 0.42f : 0.15f, 0.4f, 0.1f);
        }
        if (fill) {
            for (int k = 0; k < 8; ++k)
                song.add(toms[k / 3], at(unit + 8 + k), 0.45f + 0.04f * static_cast<float>(k), 0.4f - 0.1f * static_cast<float>(k), 0.2f);
        }
        if (bar % 8 == 0)
            song.add(cymbal, at(unit), 0.32f, -0.3f, 0.2f);

        const std::array<int, 3> tones = voicing(chord, bridging ? 60 : 57);
        for (int stab : {0, 6, 12}) {
            for (int pitch : tones)
                song.add(brass(hzOf(pitch), at(stab == 12 ? 3 : 2) * 0.8f, 2200.0f), at(unit + stab), 0.12f, -0.65f, 0.3f);
        }
        if (bridging || bar >= 16) { // rolling arpeggio
            constexpr int kOrder[] = {0, 1, 2, 1};
            for (int k = 0; k < 16; ++k) {
                const int pitch = tones[static_cast<std::size_t>(kOrder[k % 4])] + (k % 8 >= 4 ? 12 : 0);
                song.add(pluck(hzOf(pitch), 0.22f, 3000.0f), at(unit + k), k % 4 == 0 ? 0.34f : 0.25f, 0.65f, 0.25f);
            }
        }
    }
    return pack(song.render(0.9f, 0.15f), 4.0f * kUnit);
}

// 4/4 at 100, 16 bars over a grinding figure around low D and E flat.
Music bossMusic()
{
    constexpr float kUnit = 0.15f; // a sixteenth
    constexpr int kBar = 16;
    constexpr int kBars = 16;
    const std::vector<Chord> chords = {kDm, kDm, kDm, kEb, kDm, kGm, kEb, kDm, kDm, kGm, kEb, kA, kBb, kGm, kEb, kA};
    const std::vector<Note> horns = {
        {62, 12}, {63, 4}, {62, 16}, {62, 8}, {65, 8}, {67, 12}, {63, 4},
        {69, 12}, {70, 4}, {67, 8}, {65, 8}, {63, 12}, {67, 4}, {62, 16},
        {74, 12}, {75, 4}, {74, 8}, {70, 8}, {70, 8}, {69, 4}, {67, 4}, {69, 16},
        {77, 12}, {75, 4}, {74, 8}, {70, 8}, {67, 8}, {70, 8}, {69, 8}, {73, 8}};

    Mixdown song(kUnit * kBar * kBars);
    const auto at = [&](int unit) { return kUnit * static_cast<float>(unit); };

    forEachNote(horns, 0, [&](const Note& n, int start) {
        const float gain = start < 4 * kBar ? 0.26f : 0.36f;
        song.add(brass(hzOf(n.pitch), at(n.units) * 0.93f, 3600.0f), at(start), gain, 0.2f, 0.45f);
        song.add(brass(hzOf(n.pitch - 12), at(n.units) * 0.93f, 1500.0f), at(start), 0.6f * gain, -0.35f, 0.35f);
    });

    const Buffer taiko = drum(58.0f, 0.24f);
    const Buffer midDrum = drum(98.0f, 0.14f);
    const Buffer rim = drum(210.0f, 0.05f);
    const Buffer cymbal = crash();
    constexpr int kSteps[] = {0, 3, 4, 6, 8, 11, 12, 14};
    constexpr int kLift[] = {0, 0, 1, 0, 0, 0, 3, 1}; // semitones over the root
    for (int bar = 0; bar < kBars; ++bar) {
        const Chord& chord = chords[static_cast<std::size_t>(bar)];
        const int unit = bar * kBar;
        const bool second = bar >= 8;

        const int low = atOrAbove(chord.root, 33);
        for (int k = 0; k < 8; ++k) {
            // The minor-second snarl only fits over D and A; other chords step to the fifth.
            const bool snarl = chord.root == kDm.root || chord.root == kA.root;
            const int pitch = low + (snarl ? kLift[k] + (chord.third == 4 && kLift[k] == 3 ? 1 : 0) : (kLift[k] == 0 ? 0 : 7));
            const float length = at((k == 7 ? 16 : kSteps[k + 1]) - kSteps[k]) * 0.85f;
            const float gain = kSteps[k] % 8 == 0 ? 1.0f : 0.78f;
            song.add(bass(hzOf(pitch), length), at(unit + kSteps[k]), 0.38f * gain, 0.0f, 0.08f);
            song.add(brass(hzOf(pitch + 12), length, 1400.0f), at(unit + kSteps[k]), 0.36f * gain, -0.1f, 0.12f);
        }

        song.add(taiko, at(unit), 0.8f, 0.0f, 0.2f);
        song.add(taiko, at(unit + 6), 0.6f, 0.0f, 0.2f);
        song.add(taiko, at(unit + 8), 0.8f, 0.0f, 0.2f);
        song.add(midDrum, at(unit + 11), 0.45f, -0.35f, 0.25f);
        song.add(midDrum, at(unit + 14), 0.5f, 0.35f, 0.25f);
        for (int k = 2; k < 16; k += 4)
            song.add(rim, at(unit + k), second ? 0.5f : 0.32f, 0.6f, 0.3f);
        if (bar % 4 == 3) {
            for (int k = 12; k < 16; ++k)
                song.add(midDrum, at(unit + k), 0.3f + 0.12f * static_cast<float>(k - 12), 0.2f, 0.25f);
        }
        if (bar % 8 == 0)
            song.add(cymbal, at(unit), 0.3f, 0.3f, 0.3f);

        // Shivering strings, one stroke per sixteenth, high above the roars and the gun.
        for (int pitch : voicing(chord, second ? 74 : 69)) {
            Buffer pad = brass(hzOf(pitch), at(kBar) * 0.96f, 3600.0f);
            for (std::size_t i = 0; i < pad.size(); ++i) {
                const float stroke = timeOf(i) / kUnit;
                pad[i] *= 1.0f - 0.55f * smooth(2.0f * std::abs(stroke - std::floor(stroke) - 0.5f));
            }
            song.add(pad, at(unit), 0.12f, pitch % 2 == 0 ? 0.75f : -0.75f, 0.45f);
        }
    }
    return pack(song.render(1.9f, 0.16f), 4.0f * kUnit);
}

namespace {

// Folds the stereo mix of a jingle to mono and lets it die away.
Buffer jingle(Mixdown& song, float rms)
{
    const Buffer stereo = song.render(1.1f, rms);
    Buffer mono(stereo.size() / 2);
    const std::size_t fade = static_cast<std::size_t>(toFrames(0.5f));
    for (std::size_t i = 0; i < mono.size(); ++i)
        mono[i] = 0.5f * (stereo[2 * i] + stereo[2 * i + 1]) * smooth(static_cast<float>(mono.size() - 1 - i) / static_cast<float>(fade));
    return mono;
}

} // namespace

// Fanfare that turns D minor into D major.
Buffer win()
{
    Mixdown song(5.0f);
    constexpr float kUnit = 0.14f;
    const auto at = [&](int unit) { return 0.004f + kUnit * static_cast<float>(unit); };
    forEachNote({{69, 1}, {69, 1}, {69, 1}, {74, 3}, {69, 1}, {74, 1}, {78, 1}, {79, 2}, {76, 1}, {81, 10}}, 0, [&](const Note& n, int start) {
        const float length = kUnit * static_cast<float>(n.units) * 0.88f;
        song.add(brass(hzOf(n.pitch), length, 3000.0f), at(start), 0.42f, 0.0f, 0.3f);
        song.add(brass(hzOf(n.pitch - 12), length, 1600.0f), at(start), 0.25f, 0.0f, 0.3f);
    });
    const auto chord = [&](std::initializer_list<int> pitches, int start, int units) {
        for (int pitch : pitches)
            song.add(brass(hzOf(pitch), kUnit * static_cast<float>(units) * 0.9f, 1800.0f), at(start), 0.17f, 0.0f, 0.3f);
        song.add(drum(75.0f, 0.2f), at(start), 0.55f);
    };
    chord({50, 62, 66}, 3, 3);
    chord({43, 62, 67, 71}, 9, 3);
    chord({38, 50, 62, 66, 69, 74, 78}, 12, 10);
    song.add(crash(), at(12), 0.35f);
    int step = 12;
    for (int pitch : {74, 78, 81, 86, 90, 93})
        song.add(pluck(hzOf(pitch), 1.2f, 4500.0f), at(step++), 0.45f, 0.0f, 0.4f);
    return jingle(song, 0.14f);
}

// Sinking half steps over a hollow last chord.
Buffer lose()
{
    Mixdown song(5.4f);
    constexpr float kUnit = 0.38f;
    const auto at = [&](int unit) { return 0.004f + kUnit * static_cast<float>(unit); };
    forEachNote({{69, 1}, {68, 1}, {67, 1}, {66, 1}, {65, 2}, {62, 4}}, 0, [&](const Note& n, int start) {
        const float length = kUnit * static_cast<float>(n.units) * 0.9f;
        song.add(brass(hzOf(n.pitch), length, 1500.0f), at(start), 0.42f, 0.0f, 0.35f);
        song.add(reed(hzOf(n.pitch - 12), length, 0.04f), at(start), 0.2f, 0.0f, 0.3f);
    });
    song.add(bass(hzOf(45), kUnit * 1.9f), at(0), 0.5f);
    song.add(bass(hzOf(43), kUnit * 1.9f), at(2), 0.5f);
    song.add(bass(hzOf(45), kUnit * 1.9f), at(4), 0.5f);
    for (int pitch : {38, 50, 57})
        song.add(brass(hzOf(pitch), kUnit * 3.8f, 800.0f), at(6), 0.26f, 0.0f, 0.35f);
    song.add(drum(58.0f, 0.3f), at(6), 0.8f);
    return jingle(song, 0.12f);
}

} // namespace synth
