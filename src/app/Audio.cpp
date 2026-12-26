#include "app/Audio.h"

#include "core/Rng.h"
#include "core/Synth.h"

#include <miniaudio.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <system_error>
#include <thread>

namespace {

constexpr int kBlock = synth::Limiter::kBlock;
constexpr float kRate = static_cast<float>(synth::kSampleRate);
constexpr std::size_t kSoundCount = static_cast<std::size_t>(Sound::Count);
constexpr std::size_t kTrackCount = 3;
constexpr int kMaxVoices = 24;   // audible at once; more are stolen
constexpr int kVoiceSlots = 32;  // the rest are stolen voices fading out
constexpr float kPi = 3.14159265f;

struct SoundTraits {
    synth::Buffer (*make)();
    int maxVoices;       // of this sound alone
    float priority;      // against being stolen
    float pitchSpread;   // random, as a fraction
    float reach;         // distance at which positioned playback starts to get quieter
};
constexpr SoundTraits kTraits[] = {
    {synth::gunshot, 5, 1.0f, 0.05f, 60.0f},
    {synth::explosion, 5, 1.5f, 0.08f, 80.0f},
    {synth::splash, 5, 0.6f, 0.12f, 50.0f},
    {synth::pickup, 4, 2.0f, 0.0f, 90.0f}, // stays in tune with the music
    {synth::monsterHurt, 4, 1.0f, 0.10f, 70.0f},
    {synth::monsterDown, 4, 1.5f, 0.06f, 80.0f},
    {synth::whistle, 2, 3.0f, 0.01f, 90.0f},
    {synth::bossRoar, 2, 5.0f, 0.05f, 150.0f},
    {synth::trackBreak, 3, 4.0f, 0.04f, 120.0f},
    {synth::trackRepair, 2, 4.0f, 0.0f, 120.0f},
    {synth::win, 1, 20.0f, 0.0f, 100.0f},
    {synth::lose, 1, 20.0f, 0.0f, 100.0f},
    {synth::thunder, 2, 4.0f, 0.15f, 200.0f},
    {synth::fishLeap, 4, 0.8f, 0.10f, 60.0f},
    {synth::inkBomb, 4, 1.5f, 0.08f, 100.0f},
    {synth::whirlpool, 2, 3.0f, 0.03f, 100.0f},
    {synth::powerUp, 2, 4.0f, 0.0f, 120.0f},
    {synth::fanShot, 5, 1.0f, 0.05f, 60.0f},
};
static_assert(sizeof(kTraits) / sizeof(kTraits[0]) == kSoundCount, "one entry per sound");
constexpr float kTrainReach = 45.0f;

// Changes that the mixer picks up at the start of its next block.
struct Command {
    enum class Type { Play, PlayAt, Listener } type = Type::Play;
    Sound sound = Sound::Gunshot;
    float volume = 0.0f;
    float pitch = 1.0f;
    glm::vec3 position{0.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};
};

// Lock-free, for one producer (game) and one consumer (mixer).
class CommandQueue {
public:
    void push(const Command& command) // dropped when the mixer has stalled
    {
        const std::size_t tail = m_tail.load(std::memory_order_relaxed);
        const std::size_t next = (tail + 1) % m_items.size();
        if (next == m_head.load(std::memory_order_acquire))
            return;
        m_items[tail] = command;
        m_tail.store(next, std::memory_order_release);
    }
    bool pop(Command& command)
    {
        const std::size_t head = m_head.load(std::memory_order_relaxed);
        if (head == m_tail.load(std::memory_order_acquire))
            return false;
        command = m_items[head];
        m_head.store((head + 1) % m_items.size(), std::memory_order_release);
        return true;
    }

private:
    std::array<Command, 256> m_items;
    std::atomic<std::size_t> m_head{0};
    std::atomic<std::size_t> m_tail{0};
};

struct Listener {
    glm::vec3 position{0.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};
};

struct Placement {
    float left, right;
    float air; // low-pass coefficient: distance swallows the treble
};
constexpr Placement kCentered{0.7071f, 0.7071f, 1.0f};

Placement place(const Listener& listener, const glm::vec3& position, float reach)
{
    const glm::vec3 offset = position - listener.position;
    const float distance = glm::length(offset);
    const float beyond = std::max(distance - reach, 0.0f);
    const float gain = reach / (reach + 0.8f * beyond);
    // Sources close to the ear stay in the middle, so passing the camera does not flip sides at once.
    const float pan = 0.85f * glm::dot(offset, listener.right) / std::max(distance, 0.4f * reach);
    const float angle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.25f * kPi;
    const float cutoff = 18000.0f / (1.0f + beyond / 60.0f);
    return {gain * std::cos(angle), gain * std::sin(angle), 1.0f - std::exp(-2.0f * kPi * cutoff / kRate)};
}

struct Voice {
    bool active = false;
    bool stopping = false;
    bool positioned = false;
    Sound sound = Sound::Gunshot;
    float volume = 0.0f;
    float pitch = 1.0f;
    double cursor = 0.0;
    glm::vec3 position{0.0f};
    float left = 0.0f; // gains reached at the end of the last block
    float right = 0.0f;
    float filtered = 0.0f;
};

// A sound that never stops, wide in stereo.
struct Loop {
    synth::Buffer buffer;
    std::atomic<float> level{0.0f};
    float gain = 0.0f; // follows the level
    std::size_t cursor = 0;
};

// The audio side. After loading, only the mixing thread touches the plain members.
class Mixer {
public:
    std::array<synth::Buffer, kSoundCount> sounds;
    Loop sea;
    Loop rain;
    Loop whirl;
    std::array<synth::Music, kTrackCount> tracks;
    synth::TrainSound train;
    std::array<std::atomic<bool>, kTrackCount> trackReady{};

    CommandQueue commands;
    std::atomic<int> music{-1}; // index into tracks, or -1
    std::atomic<float> masterVolume{0.0f};
    std::atomic<float> musicVolume{0.0f};
    std::atomic<float> effectsVolume{0.0f};
    std::atomic<float> trainSpeed{0.0f};
    std::atomic<float> trainX{0.0f}, trainY{0.0f}, trainZ{0.0f};
    std::atomic<int> audibleVoices{0};

    void render(float* stereo, int frames)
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

private:
    const synth::Buffer& bufferOf(Sound sound) const { return sounds[static_cast<std::size_t>(sound)]; }
    static const SoundTraits& traitsOf(Sound sound) { return kTraits[static_cast<std::size_t>(sound)]; }

    float worth(const Voice& voice) const
    {
        const float left = 1.0f - static_cast<float>(voice.cursor / static_cast<double>(bufferOf(voice.sound).size()));
        return (voice.left + voice.right + 0.001f) * left * traitsOf(voice.sound).priority;
    }

    void start(const Command& command)
    {
        Voice fresh;
        fresh.active = true;
        fresh.positioned = command.type == Command::Type::PlayAt;
        fresh.sound = command.sound;
        fresh.volume = command.volume;
        fresh.pitch = command.pitch;
        fresh.position = command.position;
        const Placement target = fresh.positioned ? place(m_listener, fresh.position, traitsOf(fresh.sound).reach) : kCentered;
        fresh.left = target.left * fresh.volume;
        fresh.right = target.right * fresh.volume;

        int total = 0;
        int same = 0;
        Voice* cheapest = nullptr;
        Voice* oldestSame = nullptr;
        Voice* slot = nullptr;
        for (Voice& voice : m_voices) {
            if (!voice.active) {
                slot = &voice;
                continue;
            }
            if (voice.stopping)
                continue;
            ++total;
            if (!cheapest || worth(voice) < worth(*cheapest))
                cheapest = &voice;
            if (voice.sound == fresh.sound) {
                ++same;
                if (!oldestSame || voice.cursor > oldestSame->cursor)
                    oldestSame = &voice;
            }
        }
        if (!slot)
            return; // every spare slot is still fading: a burst nobody could tell apart
        if (same >= traitsOf(fresh.sound).maxVoices) {
            oldestSame->stopping = true;
        } else if (total >= kMaxVoices) {
            if (worth(*cheapest) > worth(fresh))
                return;
            cheapest->stopping = true;
        }
        *slot = fresh;
    }

    void mixVoice(Voice& voice)
    {
        const synth::Buffer& buffer = bufferOf(voice.sound);
        const Placement target = voice.positioned ? place(m_listener, voice.position, traitsOf(voice.sound).reach) : kCentered;
        const float level = voice.stopping ? 0.0f : voice.volume;
        const float endLeft = target.left * level;
        const float endRight = target.right * level;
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
            addRamped(i, voice.filtered, voice.left, voice.right, endLeft, endRight);
            voice.cursor += static_cast<double>(voice.pitch);
        }
        voice.left = endLeft;
        voice.right = endRight;
        if (voice.stopping)
            voice.active = false;
    }

    void addRamped(int i, float x, float left, float right, float endLeft, float endRight)
    {
        const float t = static_cast<float>(i + 1) / static_cast<float>(kBlock);
        m_block[static_cast<std::size_t>(2 * i)] += x * (left + (endLeft - left) * t);
        m_block[static_cast<std::size_t>(2 * i + 1)] += x * (right + (endRight - right) * t);
    }

    void mixTrain()
    {
        const glm::vec3 position(trainX.load(std::memory_order_relaxed), trainY.load(std::memory_order_relaxed), trainZ.load(std::memory_order_relaxed));
        const Placement target = place(m_listener, position, kTrainReach);
        train.setSpeed(trainSpeed.load(std::memory_order_relaxed));
        std::array<float, static_cast<std::size_t>(kBlock)> mono;
        train.render(mono.data(), kBlock);
        for (int i = 0; i < kBlock; ++i) {
            m_trainFiltered += target.air * (mono[static_cast<std::size_t>(i)] - m_trainFiltered);
            addRamped(i, m_trainFiltered, m_trainLeft, m_trainRight, target.left, target.right);
        }
        m_trainLeft = target.left;
        m_trainRight = target.right;
    }

    void mixLoop(Loop& loop)
    {
        const float target = std::clamp(loop.level.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float end = loop.gain + 0.01f * (target - loop.gain);
        const std::size_t size = loop.buffer.size();
        for (int i = 0; i < kBlock; ++i) {
            // The same loop half a turn apart is unrelated noise, which sounds wide.
            const float gain = loop.gain + (end - loop.gain) * static_cast<float>(i) / static_cast<float>(kBlock);
            m_block[static_cast<std::size_t>(2 * i)] += gain * loop.buffer[loop.cursor];
            m_block[static_cast<std::size_t>(2 * i + 1)] += gain * loop.buffer[(loop.cursor + size / 2) % size];
            loop.cursor = (loop.cursor + 1) % size;
        }
        loop.gain = end;
    }

    void mixMusic()
    {
        constexpr float kFadeStep = static_cast<float>(kBlock) / (kRate * 1.5f); // full crossfade in seconds
        const int wanted = music.load(std::memory_order_relaxed);
        bool jingle = false;
        for (const Voice& voice : m_voices)
            jingle = jingle || (voice.active && (voice.sound == Sound::Win || voice.sound == Sound::Lose));
        m_duck += 0.02f * ((jingle ? 0.15f : 1.0f) - m_duck);
        const float bus = m_duck * musicVolume.load(std::memory_order_relaxed);
        const float busStep = (bus - m_musicBus) / static_cast<float>(kBlock);
        for (std::size_t k = 0; k < kTrackCount; ++k) {
            if (!trackReady[k].load(std::memory_order_acquire))
                continue;
            const float target = static_cast<int>(k) == wanted ? 1.0f : 0.0f;
            const float from = m_fade[k];
            const float to = std::clamp(target, from - kFadeStep, from + kFadeStep);
            if (from <= 0.0f && to <= 0.0f) {
                m_musicCursor[k] = 0; // starts from the top next time
                continue;
            }
            // A sine curve keeps the sum of two crossfading tracks equally loud.
            const float gain = std::sin(0.5f * kPi * from);
            const float gainStep = (std::sin(0.5f * kPi * to) - gain) / static_cast<float>(kBlock);
            const std::vector<std::int16_t>& samples = tracks[k].samples;
            std::size_t cursor = m_musicCursor[k];
            for (int i = 0; i < kBlock; ++i) {
                const float n = static_cast<float>(i);
                const float scale = (gain + gainStep * n) * (m_musicBus + busStep * n) / 32768.0f;
                m_block[static_cast<std::size_t>(2 * i)] += scale * static_cast<float>(samples[cursor]);
                m_block[static_cast<std::size_t>(2 * i + 1)] += scale * static_cast<float>(samples[cursor + 1]);
                cursor = cursor + 2 == samples.size() ? 0 : cursor + 2;
            }
            m_musicCursor[k] = cursor;
            m_fade[k] = to;
        }
        m_musicBus = bus;
    }

    void mixBlock()
    {
        Command command;
        while (commands.pop(command)) {
            if (command.type == Command::Type::Listener) {
                m_listener.position = command.position;
                m_listener.right = command.right;
            } else {
                start(command);
            }
        }

        m_block.fill(0.0f);
        int audible = 0;
        for (Voice& voice : m_voices) {
            if (voice.active)
                mixVoice(voice);
            audible += voice.active ? 1 : 0;
        }
        audibleVoices.store(audible, std::memory_order_relaxed);
        mixTrain();
        mixLoop(sea);
        mixLoop(rain);
        mixLoop(whirl);
        scaleBlock(m_effects, effectsVolume);
        mixMusic();
        scaleBlock(m_master, masterVolume);
        m_limiter.process(m_block.data());
    }

    // Moves the gain to the wanted volume within the block.
    void scaleBlock(float& gain, const std::atomic<float>& volume)
    {
        const float target = std::max(volume.load(std::memory_order_relaxed), 0.0f);
        const float step = (target - gain) / static_cast<float>(kBlock);
        for (std::size_t i = 0; i < m_block.size(); ++i)
            m_block[i] *= gain + step * static_cast<float>(i / 2);
        gain = target;
    }

    std::array<float, static_cast<std::size_t>(kBlock) * 2> m_block{};
    int m_used = kBlock;
    Listener m_listener;
    std::array<Voice, static_cast<std::size_t>(kVoiceSlots)> m_voices;
    float m_trainLeft = 0.0f;
    float m_trainRight = 0.0f;
    float m_trainFiltered = 0.0f;
    std::array<float, kTrackCount> m_fade{};
    std::array<std::size_t, kTrackCount> m_musicCursor{};
    float m_duck = 1.0f;
    float m_musicBus = 0.0f;
    float m_effects = 0.0f;
    float m_master = 0.0f;
    synth::Limiter m_limiter;
};

void onDeviceData(ma_device* device, void* output, const void*, ma_uint32 frames)
{
    static_cast<Mixer*>(device->pUserData)->render(static_cast<float*>(output), static_cast<int>(frames));
}

} // namespace

struct Audio::Impl {
    Output output;
    Mixer mixer;
    ma_context context{};
    ma_device device{};
    bool contextOpen = false;
    bool deviceOpen = false;
    std::atomic<bool> ready{false};
    std::atomic<bool> quit{false};
    std::thread worker;
    Rng rng{2024};

    explicit Impl(Output where) : output(where)
    {
        worker = std::thread([this] { load(); });
    }

    ~Impl()
    {
        quit = true;
        if (worker.joinable())
            worker.join();
        if (deviceOpen)
            ma_device_uninit(&device);
        if (contextOpen)
            ma_context_uninit(&context);
    }

    bool openDevice()
    {
        // Named one by one: the default list ends with the null backend, which
        // would mix for nobody, and includes JACK, which prints to the console.
        constexpr ma_backend kSpeakers[] = {ma_backend_wasapi, ma_backend_dsound, ma_backend_winmm, ma_backend_coreaudio, ma_backend_pulseaudio, ma_backend_alsa};
        constexpr ma_backend kNothing[] = {ma_backend_null};
        constexpr ma_uint32 kSpeakerCount = sizeof(kSpeakers) / sizeof(kSpeakers[0]);
        // ALSA, the last one, fills the console with errors on a machine without a sound card.
        std::error_code error;
        const ma_uint32 usable = std::filesystem::exists("/dev/snd", error) ? kSpeakerCount : kSpeakerCount - 1;
        const bool silent = output == Output::Null;
        const ma_result opened = silent ? ma_context_init(kNothing, 1, nullptr, &context)
                                        : ma_context_init(kSpeakers, usable, nullptr, &context);
        if (opened != MA_SUCCESS)
            return false;
        contextOpen = true;
        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        config.playback.format = ma_format_f32;
        config.playback.channels = 2;
        config.sampleRate = static_cast<ma_uint32>(synth::kSampleRate);
        config.periodSizeInMilliseconds = 10;
        config.dataCallback = onDeviceData;
        config.pUserData = &mixer;
        deviceOpen = ma_device_init(&context, &config, &device) == MA_SUCCESS;
        return deviceOpen;
    }

    void load() // worker thread
    {
        if (output == Output::Nowhere || (output != Output::Offline && !openDevice()))
            return;
        for (std::size_t i = 0; i < kSoundCount; ++i)
            mixer.sounds[i] = kTraits[i].make();
        mixer.sea.buffer = synth::sea();
        mixer.rain.buffer = synth::rain();
        mixer.whirl.buffer = synth::whirl();
        if (output != Output::Offline && (quit || ma_device_start(&device) != MA_SUCCESS))
            return;
        ready.store(true, std::memory_order_release);

        synth::Music (*const compose[])() = {synth::calmMusic, synth::battleMusic, synth::bossMusic};
        for (std::size_t k = 0; k < kTrackCount && !quit; ++k) {
            mixer.tracks[k] = compose[k]();
            mixer.trackReady[k].store(true, std::memory_order_release);
        }
    }

    void setVolumes(const Audio& audio)
    {
        mixer.masterVolume.store(audio.masterVolume, std::memory_order_relaxed);
        mixer.musicVolume.store(audio.musicVolume, std::memory_order_relaxed);
        mixer.effectsVolume.store(audio.effectsVolume, std::memory_order_relaxed);
    }

    void play(Command command)
    {
        if (!ready.load(std::memory_order_acquire) || command.sound >= Sound::Count || command.volume <= 0.0f)
            return;
        const float spread = kTraits[static_cast<std::size_t>(command.sound)].pitchSpread;
        command.pitch = 1.0f + spread * rng.range(-1.0f, 1.0f);
        mixer.commands.push(command);
    }
};

Audio::Audio(Output output) : m_impl(std::make_unique<Impl>(output))
{
    m_impl->setVolumes(*this);
}

Audio::~Audio() = default;

void Audio::setListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up)
{
    m_impl->setVolumes(*this);
    const glm::vec3 right = glm::cross(forward, up);
    const float length = glm::length(right);
    if (muted || !m_impl->ready.load(std::memory_order_acquire) || !(length > 1e-6f)) // skipped time would fill the queue
        return;
    Command command;
    command.type = Command::Type::Listener;
    command.position = position;
    command.right = right / length;
    m_impl->mixer.commands.push(command);
}

void Audio::play(Sound sound, float volume)
{
    if (muted)
        return;
    Command command;
    command.sound = sound;
    command.volume = volume;
    m_impl->play(command);
}

void Audio::playAt(Sound sound, const glm::vec3& position, float volume)
{
    if (muted)
        return;
    Command command;
    command.type = Command::Type::PlayAt;
    command.sound = sound;
    command.volume = volume;
    command.position = position;
    m_impl->play(command);
}

void Audio::setTrain(const glm::vec3& position, float speed)
{
    m_impl->setVolumes(*this);
    Mixer& mixer = m_impl->mixer;
    mixer.trainX.store(position.x, std::memory_order_relaxed);
    mixer.trainY.store(position.y, std::memory_order_relaxed);
    mixer.trainZ.store(position.z, std::memory_order_relaxed);
    mixer.trainSpeed.store(std::abs(speed), std::memory_order_relaxed);
}

void Audio::setSea(float level)
{
    m_impl->setVolumes(*this);
    m_impl->mixer.sea.level.store(level, std::memory_order_relaxed);
}

void Audio::setRain(float level)
{
    m_impl->mixer.rain.level.store(level, std::memory_order_relaxed);
}

void Audio::setWhirlpool(float level)
{
    m_impl->mixer.whirl.level.store(level, std::memory_order_relaxed);
}

void Audio::setMusic(Music music)
{
    m_impl->mixer.music.store(static_cast<int>(music) - 1, std::memory_order_relaxed);
}

bool Audio::available() const { return m_impl->ready.load(std::memory_order_acquire); }

void Audio::waitUntilLoaded()
{
    if (m_impl->worker.joinable())
        m_impl->worker.join();
}

int Audio::activeVoices() const { return m_impl->mixer.audibleVoices.load(std::memory_order_relaxed); }

void Audio::render(float* stereo, int frames)
{
    if (m_impl->output == Output::Offline && available())
        m_impl->mixer.render(stereo, frames);
    else
        std::fill_n(stereo, 2 * static_cast<std::ptrdiff_t>(frames), 0.0f);
}
