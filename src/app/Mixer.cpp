#include "app/Mixer.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kRate = static_cast<float>(synth::kSampleRate);
constexpr float kBlockSeconds = static_cast<float>(synth::Limiter::kBlock) / kRate;
constexpr float kPi = 3.14159265f;

float fromDecibels(float decibels) { return std::pow(10.0f, 0.05f * decibels); }
float towards(float from, float target, float step) { return std::clamp(target, from - step, from + step); }

// Adds mono samples, one call per frame, while the gains move from one end of the block to the other.
struct Ramp {
    float left, right;
    float stepLeft, stepRight;
    float* out;

    Ramp(float* stereo, float fromLeft, float fromRight, float toLeft, float toRight)
        : left(fromLeft), right(fromRight), stepLeft((toLeft - fromLeft) / static_cast<float>(synth::Limiter::kBlock)),
          stepRight((toRight - fromRight) / static_cast<float>(synth::Limiter::kBlock)), out(stereo)
    {
    }
    void add(float forLeft, float forRight)
    {
        left += stepLeft;
        right += stepRight;
        out[0] += left * forLeft;
        out[1] += right * forRight;
        out += 2;
    }
};

} // namespace

void SoundCommandQueue::push(const SoundCommand& command)
{
    const std::size_t tail = m_tail.load(std::memory_order_relaxed);
    const std::size_t next = (tail + 1) % m_items.size();
    if (next == m_head.load(std::memory_order_acquire))
        return;
    m_items[tail] = command;
    m_tail.store(next, std::memory_order_release);
}

bool SoundCommandQueue::pop(SoundCommand& command)
{
    const std::size_t head = m_head.load(std::memory_order_relaxed);
    if (head == m_tail.load(std::memory_order_acquire))
        return false;
    command = m_items[head];
    m_head.store((head + 1) % m_items.size(), std::memory_order_release);
    return true;
}

Mixer::Mixer()
{
    for (std::atomic<float>& share : shares)
        share = 1.0f;
}

void Mixer::render(float* stereo, int frames)
{
    while (frames > 0) {
        if (m_used == kBlock) {
            mixBlock();
            m_used = 0;
        }
        const int count = std::min(frames, kBlock - m_used);
        std::copy_n(m_block.data() + 2 * m_used, 2 * count, stereo);
        stereo += 2 * count;
        m_used += count;
        frames -= count;
    }
}

Mixer::Placement Mixer::place(const glm::vec3& position, float reach) const
{
    const glm::vec3 offset = position - m_listener.position;
    const float distance = glm::length(offset);
    const float beyond = std::max(distance - reach, 0.0f);
    const float gain = reach / (reach + 0.8f * beyond);
    // Sources close to the ear stay in the middle, so passing the camera does not flip sides at once.
    const float pan = 0.85f * glm::dot(offset, m_listener.right) / std::max(distance, 0.4f * reach);
    const float angle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.25f * kPi;
    const float cutoff = 18000.0f / (1.0f + beyond / 60.0f);
    return {gain * std::cos(angle), gain * std::sin(angle), 1.0f - std::exp(-2.0f * kPi * cutoff / kRate)};
}

Mixer::Placement Mixer::place(const Voice& voice) const
{
    return voice.positioned ? place(voice.position, soundtable::of(voice.sound).reach) : Placement{0.7071f, 0.7071f, 1.0f};
}

float Mixer::worth(const Voice& voice) const
{
    const float left = 1.0f - static_cast<float>(voice.cursor / static_cast<double>(bufferOf(voice.sound).size()));
    return (voice.left + voice.right + 0.001f) * left * soundtable::of(voice.sound).priority;
}

void Mixer::start(const SoundCommand& command)
{
    const soundtable::SoundTraits& traits = soundtable::of(command.sound);
    int inGroup = 0;
    int same = 0;
    int together = 0; // equal sounds that began just now
    Voice* cheapest = nullptr;
    Voice* oldestSame = nullptr;
    Voice* slot = nullptr;
    for (Voice& voice : m_voices) {
        if (!voice.active) {
            slot = &voice;
            continue;
        }
        if (voice.stopping || soundtable::of(voice.sound).group != traits.group)
            continue;
        ++inGroup;
        if (!cheapest || worth(voice) < worth(*cheapest))
            cheapest = &voice;
        if (voice.sound == command.sound) {
            ++same;
            together += voice.cursor < 0.04 * synth::kSampleRate ? 1 : 0;
            if (!oldestSame || voice.cursor > oldestSame->cursor)
                oldestSame = &voice;
        }
    }
    if (!slot)
        return; // every spare slot is still fading: a burst nobody could tell apart

    Voice fresh;
    fresh.active = true;
    fresh.waits = !paused.load(std::memory_order_relaxed); // what begins in a pause belongs to the menu
    fresh.positioned = command.type == SoundCommand::Type::PlayAt;
    fresh.sound = command.sound;
    fresh.volume = command.volume / static_cast<float>(1 + together); // equal waves would add up to a bang
    fresh.pitch = command.pitch;
    fresh.position = command.position;
    const Placement target = place(fresh);
    fresh.left = target.left * fresh.volume;
    fresh.right = target.right * fresh.volume;

    if (same >= traits.maxVoices) {
        oldestSame->stopping = true;
    } else if (inGroup >= soundtable::of(traits.group).maxVoices) {
        if (worth(*cheapest) > worth(fresh))
            return;
        cheapest->stopping = true;
    }
    *slot = fresh;
}

void Mixer::mixVoice(Voice& voice)
{
    const float share = voice.waits ? m_running : 1.0f;
    if (share <= 0.0f && voice.left == 0.0f && voice.right == 0.0f)
        return;
    const synth::Buffer& buffer = bufferOf(voice.sound);
    const Placement target = place(voice);
    const float level = voice.stopping ? 0.0f : share * voice.volume;
    Ramp ramp(bus(soundtable::of(voice.sound).group).data(), voice.left, voice.right, target.left * level, target.right * level);
    const double last = static_cast<double>(buffer.size() - 1);
    for (int i = 0; i < kBlock; ++i) {
        if (voice.cursor >= last) {
            voice.active = false;
            return;
        }
        const std::size_t k = static_cast<std::size_t>(voice.cursor);
        const float fraction = static_cast<float>(voice.cursor - static_cast<double>(k));
        const float x = buffer[k] + (buffer[k + 1] - buffer[k]) * fraction;
        voice.filtered += target.air * (x - voice.filtered);
        ramp.add(voice.filtered, voice.filtered);
        voice.cursor += static_cast<double>(voice.pitch);
    }
    voice.left = target.left * level;
    voice.right = target.right * level;
    if (voice.stopping)
        voice.active = false;
}

void Mixer::mixTrain()
{
    const glm::vec3 position(trainX.load(std::memory_order_relaxed), trainY.load(std::memory_order_relaxed), trainZ.load(std::memory_order_relaxed));
    const Placement target = place(position, soundtable::kTrainReach);
    const float left = soundtable::kTrainGain * target.left;
    const float right = soundtable::kTrainGain * target.right;
    train.setSpeed(trainSpeed.load(std::memory_order_relaxed));
    std::array<float, static_cast<std::size_t>(kBlock)> mono;
    train.render(mono.data(), kBlock);
    Ramp ramp(bus(SoundGroup::Train).data(), m_trainLeft, m_trainRight, left, right);
    for (float x : mono) {
        m_trainFiltered += target.air * (x - m_trainFiltered);
        ramp.add(m_trainFiltered, m_trainFiltered);
    }
    m_trainLeft = left;
    m_trainRight = right;
}

void Mixer::mixLoop(Loop& loop)
{
    const float target = std::clamp(loop.level.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float end = std::abs(target - loop.gain) < 1e-4f ? target : loop.gain + 0.01f * (target - loop.gain);
    const std::size_t size = loop.buffer.size();
    Ramp ramp(bus(SoundGroup::Ambience).data(), loop.gain, loop.gain, end, end);
    for (int i = 0; i < kBlock; ++i) {
        // The same loop half a turn apart is unrelated noise, which sounds wide.
        ramp.add(loop.buffer[loop.cursor], loop.buffer[(loop.cursor + size / 2) % size]);
        loop.cursor = (loop.cursor + 1) % size;
    }
    loop.gain = end;
}

// A new track begins on a beat of the old one. A fanfare is music, too: the tracks wait until it is nearly over.
void Mixer::chooseTrack()
{
    for (const Voice& voice : m_voices) {
        const bool fanfare = voice.active && (voice.sound == Sound::Win || voice.sound == Sound::Lose);
        if (fanfare && voice.cursor + 0.5 * synth::kSampleRate < static_cast<double>(bufferOf(voice.sound).size())) {
            m_track = -1;
            return;
        }
    }
    const int wanted = music.load(std::memory_order_relaxed);
    if (wanted == m_track || (wanted >= 0 && !tracks[static_cast<std::size_t>(wanted)].ready.load(std::memory_order_acquire)))
        return;
    if (m_track >= 0) {
        const Track& old = tracks[static_cast<std::size_t>(m_track)];
        const int sinceBeat = static_cast<int>(old.cursor / 2) % old.music.beat;
        if (sinceBeat >= kBlock)
            return;
    }
    m_track = wanted;
}

void Mixer::mixMusic()
{
    constexpr float kFadeIn = kBlockSeconds / 0.008f; // the notes have an attack of their own
    constexpr float kFadeOut = kBlockSeconds / 0.6f;
    chooseTrack();
    for (std::size_t k = 0; k < tracks.size(); ++k) {
        Track& track = tracks[k];
        const float fade = static_cast<int>(k) == m_track ? std::min(track.fade + kFadeIn, 1.0f) : std::max(track.fade - kFadeOut, 0.0f);
        if (track.fade <= 0.0f && fade <= 0.0f) {
            track.cursor = 0; // starts from the top next time
            continue;
        }
        const float from = track.gain * track.fade / 32768.0f;
        const float to = track.gain * fade / 32768.0f;
        const std::vector<std::int16_t>& samples = track.music.samples;
        Ramp ramp(bus(SoundGroup::Music).data(), from, from, to, to);
        for (int i = 0; i < kBlock; ++i) {
            ramp.add(static_cast<float>(samples[track.cursor]), static_cast<float>(samples[track.cursor + 1]));
            track.cursor = track.cursor + 2 == samples.size() ? 0 : track.cursor + 2;
        }
        track.fade = fade;
    }
}

// Every group gives way to the loud ones: at once, and it comes back slowly enough that nobody hears it breathe.
void Mixer::balance()
{
    const float attack = 1.0f - std::exp(-kBlockSeconds / 0.010f);
    const float release = 1.0f - std::exp(-kBlockSeconds / 0.300f);
    const float master = std::max(masterVolume.load(std::memory_order_relaxed), 0.0f);
    const auto slider = [&](std::size_t group) {
        const std::atomic<float>& volume = group == static_cast<std::size_t>(SoundGroup::Music) ? musicVolume : effectsVolume;
        return std::max(volume.load(std::memory_order_relaxed), 0.0f);
    };
    for (std::size_t g = 0; g < m_buses.size(); ++g) {
        float sum = 0.0f;
        for (float x : m_buses[g])
            sum += x * x;
        const float size = slider(g) * std::sqrt(sum / static_cast<float>(kBlock));
        const float loud = std::min(size / soundtable::of(static_cast<SoundGroup>(g)).loudAt, 1.0f);
        m_loud[g] = std::abs(loud - m_loud[g]) < 1e-4f ? loud : m_loud[g] + (loud > m_loud[g] ? attack : release) * (loud - m_loud[g]);
    }

    m_block.fill(0.0f);
    for (std::size_t g = 0; g < m_buses.size(); ++g) {
        const soundtable::GroupTraits& traits = soundtable::of(static_cast<SoundGroup>(g));
        float decibels = 0.0f;
        for (std::size_t k = 0; k < m_loud.size(); ++k)
            decibels = std::max(decibels, traits.givesWay[k] * m_loud[k]);
        const float share = fromDecibels(-decibels);
        shares[g].store(share, std::memory_order_relaxed);
        const float gain = master * slider(g) * share * (traits.paused + (1.0f - traits.paused) * m_running);
        Ramp ramp(m_block.data(), m_gains[g], m_gains[g], gain, gain);
        for (std::size_t i = 0; i < m_block.size(); i += 2)
            ramp.add(m_buses[g][i], m_buses[g][i + 1]);
        m_gains[g] = gain;
    }
}

void Mixer::mixBlock()
{
    constexpr float kPauseFade = 0.15f; // seconds
    m_running = towards(m_running, paused.load(std::memory_order_relaxed) ? 0.0f : 1.0f, kBlockSeconds / kPauseFade);
    for (SoundCommand command; commands.pop(command);) {
        if (command.type == SoundCommand::Type::Listener)
            m_listener = {command.position, command.right};
        else
            start(command);
    }

    for (Block& block : m_buses)
        block.fill(0.0f);
    int audible = 0;
    for (Voice& voice : m_voices) {
        if (voice.active)
            mixVoice(voice);
        audible += voice.active ? 1 : 0;
    }
    audibleVoices.store(audible, std::memory_order_relaxed);
    mixTrain();
    for (Loop& loop : loops)
        mixLoop(loop);
    mixMusic();
    balance();
    m_limiter.process(m_block.data());
}
