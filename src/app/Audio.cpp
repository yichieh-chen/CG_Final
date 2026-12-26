#include "app/Audio.h"

#include "app/Mixer.h"
#include "app/SoundTable.h"
#include "core/Rng.h"

#include <miniaudio.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <system_error>
#include <thread>

namespace {

using soundtable::kSoundCount;
using soundtable::kTrackCount;

float fromDecibels(float decibels) { return std::pow(10.0f, 0.05f * decibels); }

void setLevel(synth::Buffer& buffer, float level)
{
    const float gain = fromDecibels(level - synth::lufs(buffer));
    for (float& x : buffer)
        x *= gain;
}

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
        std::thread title([this] { compose(0); }); // heard first
        makeEffects();
        if (output == Output::Offline || (!quit && ma_device_start(&device) == MA_SUCCESS)) {
            ready.store(true, std::memory_order_release);
            for (std::size_t k = 1; k < kTrackCount && !quit; ++k)
                compose(k);
        }
        title.join();
    }

    void makeEffects()
    {
        for (std::size_t i = 0; i < kSoundCount; ++i) {
            const soundtable::SoundTraits& traits = soundtable::of(static_cast<Sound>(i));
            mixer.sounds[i] = traits.make();
            setLevel(mixer.sounds[i], traits.level);
        }
        for (std::size_t i = 0; i < soundtable::kLoopCount; ++i) {
            const soundtable::LoopTraits& traits = soundtable::of(static_cast<soundtable::Loop>(i));
            mixer.loops[i].buffer = traits.make();
            setLevel(mixer.loops[i].buffer, traits.level);
        }
    }

    void compose(std::size_t k)
    {
        synth::Music (*const kPieces[kTrackCount])() = {synth::calmMusic, synth::battleMusic, synth::bossMusic};
        Mixer::Track& track = mixer.tracks[k];
        track.music = kPieces[k]();
        track.gain = fromDecibels(soundtable::kMusicLevels[k] - track.music.loudness);
        track.ready.store(true, std::memory_order_release);
    }

    void setLoop(soundtable::Loop loop, float level)
    {
        mixer.loops[static_cast<std::size_t>(loop)].level.store(level, std::memory_order_relaxed);
    }

    void setVolumes(const Audio& audio)
    {
        mixer.masterVolume.store(audio.masterVolume, std::memory_order_relaxed);
        mixer.musicVolume.store(audio.musicVolume, std::memory_order_relaxed);
        mixer.effectsVolume.store(audio.effectsVolume, std::memory_order_relaxed);
    }

    void play(SoundCommand command)
    {
        if (!ready.load(std::memory_order_acquire) || command.sound >= Sound::Count || command.volume <= 0.0f)
            return;
        // No two shots are equal.
        const soundtable::SoundTraits& traits = soundtable::of(command.sound);
        command.pitch = 1.0f + traits.pitchSpread * rng.range(-1.0f, 1.0f);
        command.volume *= fromDecibels(traits.levelSpread * rng.range(-1.0f, 1.0f));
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
    SoundCommand command;
    command.type = SoundCommand::Type::Listener;
    command.position = position;
    command.right = right / length;
    m_impl->mixer.commands.push(command);
}

void Audio::play(Sound sound, float volume)
{
    if (muted)
        return;
    SoundCommand command;
    command.sound = sound;
    command.volume = volume;
    m_impl->play(command);
}

void Audio::playAt(Sound sound, const glm::vec3& position, float volume)
{
    if (muted)
        return;
    SoundCommand command;
    command.type = SoundCommand::Type::PlayAt;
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
    m_impl->setLoop(soundtable::Loop::Sea, level);
}

void Audio::setRain(float level)
{
    m_impl->setLoop(soundtable::Loop::Rain, level);
}

void Audio::setWhirlpool(float level)
{
    m_impl->setLoop(soundtable::Loop::Whirl, level);
}

void Audio::setBigWave(float level)
{
    m_impl->setLoop(soundtable::Loop::Roller, level);
}

void Audio::setMusic(Music music)
{
    m_impl->mixer.music.store(static_cast<int>(music) - 1, std::memory_order_relaxed);
}

void Audio::setPaused(bool paused) { m_impl->mixer.paused.store(paused, std::memory_order_relaxed); }

bool Audio::available() const { return m_impl->ready.load(std::memory_order_acquire); }

void Audio::waitUntilLoaded()
{
    if (m_impl->worker.joinable())
        m_impl->worker.join();
}

int Audio::activeVoices() const { return m_impl->mixer.audibleVoices.load(std::memory_order_relaxed); }

float Audio::groupShare(SoundGroup group) const { return m_impl->mixer.shares[static_cast<std::size_t>(group)].load(std::memory_order_relaxed); }

void Audio::render(float* stereo, int frames)
{
    if (m_impl->output == Output::Offline && available())
        m_impl->mixer.render(stereo, frames);
    else
        std::fill_n(stereo, 2 * static_cast<std::ptrdiff_t>(frames), 0.0f);
}
