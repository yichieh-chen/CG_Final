#include "app/Audio.h"
#include "check.h"
#include "core/Synth.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

namespace {

constexpr float kRate = static_cast<float>(synth::kSampleRate);

struct Stats {
    float peak = 0.0f;
    float rms = 0.0f;
    float mean = 0.0f;
    float largestStep = 0.0f;
};

Stats measure(const std::vector<float>& x, std::size_t stride = 1, std::size_t offset = 0)
{
    Stats stats;
    double sum = 0.0;
    double squares = 0.0;
    std::size_t count = 0;
    for (std::size_t i = offset; i < x.size(); i += stride, ++count) {
        CHECK(std::isfinite(x[i]));
        stats.peak = std::max(stats.peak, std::abs(x[i]));
        if (i >= stride)
            stats.largestStep = std::max(stats.largestStep, std::abs(x[i] - x[i - stride]));
        sum += x[i];
        squares += static_cast<double>(x[i]) * x[i];
    }
    stats.mean = static_cast<float>(sum / static_cast<double>(count));
    stats.rms = static_cast<float>(std::sqrt(squares / static_cast<double>(count)));
    return stats;
}

// Strength of one frequency (Goertzel).
float tone(const std::vector<float>& x, float hz, float from, float to)
{
    const double w = 2.0 * 3.14159265358979 * static_cast<double>(hz) / synth::kSampleRate;
    const double c = 2.0 * std::cos(w);
    double a = 0.0;
    double b = 0.0;
    const std::size_t first = static_cast<std::size_t>(from * kRate);
    const std::size_t last = std::min(x.size(), static_cast<std::size_t>(to * kRate));
    for (std::size_t i = first; i < last; ++i) {
        const double next = x[i] + c * a - b;
        b = a;
        a = next;
    }
    return static_cast<float>(std::sqrt(std::max(a * a + b * b - c * a * b, 0.0)) / static_cast<double>(last - first));
}

float dominant(const std::vector<float>& x, float low, float high, float from, float to)
{
    float best = low;
    float strongest = 0.0f;
    for (float hz = low; hz < high; hz *= 1.004f) {
        const float strength = tone(x, hz, from, to);
        if (strength > strongest) {
            strongest = strength;
            best = hz;
        }
    }
    return best;
}

bool closeTo(float value, float expected, float tolerance) { return std::abs(value / expected - 1.0f) < tolerance; }

void testEffects()
{
    struct Case {
        synth::Buffer (*make)();
        float shortest, longest;
    };
    const Case cases[] = {
        {synth::gunshot, 0.15f, 0.5f}, {synth::explosion, 1.2f, 2.5f}, {synth::splash, 0.6f, 1.6f}, {synth::pickup, 0.3f, 1.2f},
        {synth::monsterHurt, 0.2f, 0.8f}, {synth::monsterDown, 0.8f, 2.0f}, {synth::whistle, 1.2f, 2.5f}, {synth::bossRoar, 2.0f, 3.5f},
        {synth::trackBreak, 1.0f, 2.2f}, {synth::trackRepair, 1.0f, 2.2f}, {synth::win, 3.0f, 6.0f}, {synth::lose, 3.0f, 6.0f},
        {synth::thunder, 1.2f, 6.0f}, {synth::fishLeap, 0.3f, 0.5f}, {synth::inkBomb, 0.3f, 1.6f}, {synth::whirlpool, 0.6f, 4.0f}, {synth::powerUp, 0.3f, 1.6f}, {synth::weakHit, 0.3f, 1.0f}};
    for (const Case& item : cases) {
        const synth::Buffer x = item.make();
        const float seconds = static_cast<float>(x.size()) / kRate;
        CHECK(seconds >= item.shortest && seconds <= item.longest);
        const Stats stats = measure(x);
        CHECK(stats.peak > 0.2f && stats.peak < 1.0f);
        CHECK(stats.rms > 0.04f && stats.rms < 0.3f);
        CHECK(std::abs(stats.mean) < 0.002f);
        CHECK(std::abs(x.front()) < 0.001f && std::abs(x.back()) < 0.001f);
        CHECK(x == item.make());
    }
}

void testPitches()
{
    const synth::Buffer whistle = synth::whistle();
    for (float hz : {440.0f, 523.25f, 659.26f})
        CHECK(closeTo(dominant(whistle, hz * 0.95f, hz * 1.05f, 0.8f, 1.4f), hz, 0.012f));
    CHECK(closeTo(dominant(synth::pickup(), 800.0f, 4000.0f, 0.3f, 0.8f), 2349.3f, 0.01f));
    CHECK(dominant(synth::bossRoar(), 40.0f, 2000.0f, 0.5f, 1.5f) < 700.0f);
    const synth::Buffer bomb = synth::inkBomb(); // a deep shot, then a whistle that falls
    CHECK(dominant(bomb, 40.0f, 3000.0f, 0.0f, 0.1f) < 200.0f);
    CHECK(dominant(bomb, 700.0f, 3000.0f, 0.25f, 0.3f) > 1.4f * dominant(bomb, 700.0f, 3000.0f, 0.7f, 0.75f));

    // The first full beat of the calm melody is a D5 on the plucked string.
    const synth::Music calm = synth::calmMusic();
    std::vector<float> mono;
    for (int i = 0; i < synth::kSampleRate * 2; ++i) {
        const std::size_t k = static_cast<std::size_t>(2 * i);
        mono.push_back(static_cast<float>(calm.samples[k] + calm.samples[k + 1]) / 65536.0f);
    }
    CHECK(closeTo(dominant(mono, 555.0f, 620.0f, 0.55f, 1.2f), 587.33f, 0.006f));
}

void testMusic()
{
    for (const synth::Music& music : {synth::calmMusic(), synth::battleMusic(), synth::bossMusic()}) {
        const float seconds = static_cast<float>(music.frames()) / kRate;
        CHECK(seconds > 25.0f && seconds <= 40.0f);
        std::vector<float> x;
        for (std::int16_t s : music.samples)
            x.push_back(static_cast<float>(s) / 32768.0f);
        for (std::size_t channel = 0; channel < 2; ++channel) {
            const Stats stats = measure(x, 2, channel);
            CHECK(stats.peak < 0.96f && stats.rms > 0.08f && stats.rms < 0.22f && std::abs(stats.mean) < 0.001f);
            // The loop point is no rougher than ordinary passages.
            CHECK(std::abs(x[channel] - x[x.size() - 2 + channel]) < 0.05f);
        }
        const std::size_t second = static_cast<std::size_t>(synth::kSampleRate) * 2;
        for (std::size_t start = 0; start + second <= x.size(); start += second) // no holes
            CHECK(measure(std::vector<float>(x.begin() + static_cast<std::ptrdiff_t>(start), x.begin() + static_cast<std::ptrdiff_t>(start + second))).rms > 0.03f);
    }
}

void testLoop(const synth::Buffer& x)
{
    const Stats stats = measure(x);
    CHECK(stats.peak < 0.6f && stats.rms > 0.02f && stats.rms < 0.12f && std::abs(stats.mean) < 0.001f);
    CHECK(std::abs(x.front() - x.back()) <= stats.largestStep);
    // Equally loud on both sides of the seam.
    const std::ptrdiff_t part = synth::kSampleRate / 10;
    const float head = measure(std::vector<float>(x.begin(), x.begin() + part)).rms;
    const float tail = measure(std::vector<float>(x.end() - part, x.end())).rms;
    CHECK(closeTo(head, tail, 0.25f));
}

// First a bright crack, then a deeper rolling that lasts for seconds.
void testThunder()
{
    const synth::Buffer x = synth::thunder();
    const auto part = [&](float from, float to) {
        return std::vector<float>(x.begin() + static_cast<std::ptrdiff_t>(from * kRate), x.begin() + static_cast<std::ptrdiff_t>(to * kRate));
    };
    // Grows with the frequency.
    const auto brightness = [](const std::vector<float>& sound) {
        double steps = 0.0;
        double size = 0.0;
        for (std::size_t i = 1; i < sound.size(); ++i) {
            steps += static_cast<double>(std::abs(sound[i] - sound[i - 1]));
            size += static_cast<double>(std::abs(sound[i]));
        }
        return steps / size;
    };
    const float crack = measure(part(0.0f, 0.3f)).rms;
    const float rolling = measure(part(0.5f, 3.0f)).rms;
    const float tail = measure(part(3.5f, 5.0f)).rms;
    CHECK(crack > 2.0f * rolling && rolling > 2.0f * tail && tail > 0.005f);
    CHECK(brightness(part(0.0f, 0.3f)) > 2.0 * brightness(part(2.0f, 4.0f)));
}

int countBeats(float speed)
{
    synth::TrainSound train;
    train.setSpeed(speed);
    std::vector<float> x(static_cast<std::size_t>(synth::kSampleRate) * 12);
    train.render(x.data(), static_cast<int>(x.size()));
    CHECK(measure(x).peak < 0.8f);
    // Exhaust beats stand out as rises of the short-term level.
    const std::size_t window = 960;
    std::vector<float> level;
    for (std::size_t i = x.size() / 6; i + window <= x.size(); i += window) {
        double sum = 0.0;
        for (std::size_t k = 0; k < window; ++k)
            sum += static_cast<double>(x[i + k]) * x[i + k];
        level.push_back(static_cast<float>(sum));
    }
    const float top = *std::max_element(level.begin(), level.end());
    int beats = 0;
    for (std::size_t i = 1; i < level.size(); ++i)
        beats += level[i] > 0.12f * top && level[i - 1] <= 0.12f * top ? 1 : 0;
    return beats;
}

void testTrain()
{
    CHECK(synth::TrainSound::chuffsPerSecond(50.0f) > 1.5f * synth::TrainSound::chuffsPerSecond(20.0f));
    const int slow = countBeats(6.0f);
    const int fast = countBeats(20.0f);
    CHECK(closeTo(static_cast<float>(slow), 10.0f * synth::TrainSound::chuffsPerSecond(6.0f), 0.3f));
    CHECK(fast > 2 * slow);

    synth::TrainSound still;
    std::vector<float> x(48000, 1.0f);
    still.render(x.data(), 48000);
    CHECK(measure(x).peak == 0.0f);
}

void testLimiter()
{
    synth::Limiter limiter;
    std::vector<float> x;
    for (int i = 0; i < 64 * synth::Limiter::kBlock; ++i) {
        const float loud = i > 2000 && i < 5000 ? 4.0f : 0.5f;
        const float y = loud * std::sin(0.05f * static_cast<float>(i));
        x.push_back(y);
        x.push_back(-y);
    }
    for (std::size_t i = 0; i < x.size(); i += static_cast<std::size_t>(synth::Limiter::kBlock) * 2)
        limiter.process(&x[i]);
    const Stats stats = measure(x);
    CHECK(stats.peak <= synth::Limiter::kCeiling + 1e-4f);
    CHECK(stats.peak > 0.7f);
    const std::vector<float> quiet(x.begin() + 256, x.begin() + 3500); // untouched before the burst
    CHECK(closeTo(measure(quiet).peak, 0.5f, 0.01f));
}

std::vector<float> pull(Audio& audio, float seconds)
{
    std::vector<float> x(static_cast<std::size_t>(seconds * kRate) * 2);
    audio.render(x.data(), static_cast<int>(x.size() / 2));
    return x;
}

void testMixer()
{
    Audio audio(Audio::Output::Offline);
    audio.waitUntilLoaded();
    CHECK(audio.available());
    CHECK(measure(pull(audio, 0.5f)).peak == 0.0f);

    // Left, right, and quieter with distance.
    audio.setListener({0, 0, 0}, {0, 0, -1}, {0, 1, 0});
    const auto shot = [&](const glm::vec3& position) {
        audio.playAt(Sound::BossRoar, position);
        const std::vector<float> x = pull(audio, 4.0f);
        return glm::vec2(measure(x, 2, 0).rms, measure(x, 2, 1).rms);
    };
    const glm::vec2 right = shot({100, 0, 0});
    const glm::vec2 left = shot({-100, 0, 0});
    const glm::vec2 ahead = shot({0, 0, -100});
    const glm::vec2 distant = shot({0, 0, -400});
    CHECK(right.y > 3.0f * right.x);
    CHECK(left.x > 3.0f * left.y);
    CHECK(closeTo(ahead.x, ahead.y, 0.02f));
    CHECK(distant.x < 0.65f * ahead.x && distant.x > 0.15f * ahead.x);
    CHECK(audio.activeVoices() == 0);

    // A storm of effects is held to the voice limit and never clips.
    float peak = 0.0f;
    for (int frame = 0; frame < 300; ++frame) {
        for (int k = 0; k < static_cast<int>(Sound::Count); ++k)
            audio.playAt(static_cast<Sound>(k), {10.0f * static_cast<float>(k), 0, -20});
        audio.setTrain({0, 0, 0}, 60.0f);
        audio.setSea(1.0f);
        audio.setMusic(Audio::Music::Battle);
        peak = std::max(peak, measure(pull(audio, 1.0f / 60.0f)).peak);
        CHECK(audio.activeVoices() <= 40);
    }
    CHECK(peak > 0.5f && peak <= synth::Limiter::kCeiling + 1e-3f);

    audio.setTrain({0, 0, 0}, 0.0f);
    audio.setSea(0.0f);
    audio.setMusic(Audio::Music::None);
    pull(audio, 12.0f);
    CHECK(audio.activeVoices() == 0);
    CHECK(measure(pull(audio, 1.0f)).peak < 0.001f);

    // Stealing fades out: a smooth sound cut short leaves no step.
    const auto whistles = [&](int count) {
        for (int i = 0; i < count; ++i) {
            audio.play(Sound::Whistle, 0.5f);
            const float step = measure(pull(audio, 0.8f)).largestStep;
            CHECK(step < 0.12f);
        }
    };
    whistles(6);
    pull(audio, 3.0f);

    // The music keeps its level through a crossfade.
    audio.setMusic(Audio::Music::Calm);
    pull(audio, 3.0f);
    audio.setMusic(Audio::Music::Boss);
    for (int i = 0; i < 8; ++i)
        CHECK(measure(pull(audio, 0.5f)).rms > 0.02f);

    // Muting works, and bad input does not get through.
    audio.masterVolume = 0.0f;
    audio.setSea(1.0f);
    audio.setListener({0, 0, 0}, {0, 1, 0}, {0, 1, 0});
    pull(audio, 0.1f);
    CHECK(measure(pull(audio, 0.5f)).peak == 0.0f);
}

void testDevices()
{
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    {
        Audio audio; // may or may not find a device
        CHECK(Clock::now() - start < std::chrono::milliseconds(100));
        audio.play(Sound::Gunshot);
        audio.setMusic(Audio::Music::Boss);
    } // destroyed while still loading

    Audio audio(Audio::Output::Null);
    audio.waitUntilLoaded();
    CHECK(audio.available());
    int most = 0;
    for (int frame = 0; frame < 180; ++frame) {
        const float t = static_cast<float>(frame) / 60.0f;
        audio.setListener({0, 60, 170}, {0, -0.3f, -1}, {0, 1, 0});
        audio.setTrain({100.0f * std::cos(t), 10, 100.0f * std::sin(t)}, 30.0f);
        audio.setSea(0.5f);
        audio.setMusic(static_cast<Audio::Music>(frame / 20 % 4));
        audio.playAt(static_cast<Sound>(frame % static_cast<int>(Sound::Count)), {t, 0, 0});
        most = std::max(most, audio.activeVoices());
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    CHECK(most > 5 && most <= 40);
}

} // namespace

int main()
{
    testEffects();
    testPitches();
    testMusic();
    testLoop(synth::sea());
    testLoop(synth::rain());
    testThunder();
    testTrain();
    testLimiter();
    testMixer();
    testDevices();
    return 0;
}
