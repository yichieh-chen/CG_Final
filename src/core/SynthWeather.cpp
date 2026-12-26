#include "core/SynthKit.h"

#include <glm/glm.hpp>

namespace synth {

namespace {

constexpr float kSpeedOfSound = 340.0f; // metres per second

// The pressure wave of air that is heated at once: up, straight down, and back.
void addShockWave(Buffer& buffer, float start, float seconds, float gain)
{
    const std::size_t first = static_cast<std::size_t>(start * kRate);
    const std::size_t length = static_cast<std::size_t>(seconds * kRate);
    for (std::size_t i = 0; i < length && first + i < buffer.size(); ++i)
        buffer[first + i] += gain * (1.0f - 2.0f * static_cast<float>(i) / static_cast<float>(length));
}

} // namespace

// A lightning channel is kilometres long and crooked, and all of it bangs in the same moment. The ear hears
// the near pieces first, as a crack, and the others for seconds after that. A piece is loudest across its own
// direction. Where the channel runs across the line of sight for a while, many pieces are equally far away
// and equally loud: these are the claps in the rolling.
Buffer thunder()
{
    constexpr float kPiece = 3.0f; // metres
    constexpr float kNearest = 300.0f;
    constexpr float kLongest = 5.8f; // seconds
    Buffer buffer = silence(kLongest);
    Rng rng(22);
    glm::vec3 place(kNearest, 0.0f, 0.0f); // the ear is at the origin
    glm::vec3 course(0.0f);
    float turn = 0.0f; // metres to the next change of the course
    for (int i = 0; i < 4000; ++i) {
        turn -= kPiece;
        if (turn < 0.0f) {
            turn = rng.range(40.0f, 200.0f);
            const float around = rng.range(-kPi, kPi);
            const float up = rng.range(-0.2f, 1.2f);
            course = glm::vec3(std::cos(up) * std::cos(around), std::sin(up), std::cos(up) * std::sin(around));
        }
        const glm::vec3 direction = glm::normalize(course + 0.4f * glm::vec3(noise(rng), noise(rng), noise(rng)));
        place += kPiece * direction;
        place.y = std::abs(place.y); // the ground
        const float distance = glm::length(place);
        const float along = glm::dot(direction, place) / distance;
        const float across = 1.0f - along * along;
        // On a long way the wave is stretched, which is heard as deeper, and scattered, which turns bangs into rolling.
        const float way = distance / kNearest;
        const float start = 0.06f + (distance - kNearest) / kSpeedOfSound + 0.10f * std::max(way - 1.0f, 0.0f) * rng.uniform() * rng.uniform();
        const float length = 0.0035f * std::sqrt(way) * rng.range(0.6f, 1.6f);
        if (start > 0.0f && start < kLongest)
            addShockWave(buffer, start, length, mix(0.2f, 1.0f, across * across) / way);
    }
    // And the air swallows the treble.
    Filter air;
    for (std::size_t i = 0; i < buffer.size(); ++i)
        buffer[i] = air.step(buffer[i], 260.0f + 9000.0f * std::exp(-timeOf(i) / 0.30f), 0.6f).low;
    finish(buffer, 0.45f); // bends the crack, or the rolling would be lost after it
    return buffer;
}

Buffer rain()
{
    constexpr float kLength = 9.0f;
    Buffer buffer = silence(kLength + 1.0f);
    Rng rng(32);
    Filter hiss;
    Filter patter;
    OnePole soft;
    for (std::size_t i = 0; i < buffer.size(); ++i) { // so many drops that they are only noise
        const float turn = 2.0f * kPi * timeOf(i) / kLength; // whole cycles per loop
        const float gust = 0.5f + 0.3f * std::sin(turn + 0.4f) + 0.2f * std::sin(3.0f * turn + 2.0f);
        const float x = noise(rng);
        const float drops = (0.7f + 0.3f * gust) * hiss.step(x, 3600.0f, 0.5f).band + (0.45f + 0.5f * gust) * patter.step(x, 1000.0f + 500.0f * gust, 0.7f).band;
        buffer[i] = soft.low(drops, OnePole::coefficient(5000.0f));
    }
    foldLoop(buffer, static_cast<std::size_t>(toFrames(kLength)));
    // The ones nearby: each closes a bubble in the water, which rings at a pitch that rises a little.
    for (int drop = 0; drop < 1600; ++drop) {
        const std::size_t first = static_cast<std::size_t>(rng.uniform() * static_cast<float>(buffer.size()));
        const float hz = 1300.0f * std::exp2(rng.range(0.0f, 2.2f));
        const float decay = rng.range(0.004f, 0.012f);
        const float nearness = rng.uniform();
        const float gain = 0.1f + 1.5f * nearness * nearness * nearness * nearness;
        Phase ring;
        for (std::size_t i = 0; i < static_cast<std::size_t>(toFrames(7.0f * decay)); ++i) {
            const float t = timeOf(i);
            buffer[(first + i) % buffer.size()] += gain * strike(t, 0.0004f, decay) * ring.sine(hz * (1.0f + 0.25f * t / decay));
        }
    }
    setLoudness(buffer, 0.055f);
    return buffer;
}

} // namespace synth
