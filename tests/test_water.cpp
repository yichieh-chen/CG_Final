#include "check.h"
#include "render/Water.h"

#include <algorithm>
#include <cmath>

int main()
{
    WaterSettings settings;
    settings.sineAmplitude = 0.8f;
    WaterSettings doubled = settings;
    doubled.sineAmplitude = 1.6f;
    WaterSettings off = settings;
    off.sineWaves = false;

    float lowest = 0.0f;
    float highest = 0.0f;
    for (int i = 0; i < 4000; ++i) {
        const float s = static_cast<float>(i);
        const glm::vec2 xz(std::fmod(s * 7.31f, 200.0f) - 100.0f, std::fmod(s * 3.17f, 200.0f) - 100.0f);
        const float time = s * 0.05f;
        const float height = sineWaveHeight(settings, xz, time);
        lowest = std::min(lowest, height);
        highest = std::max(highest, height);
        CHECK(std::abs(height) <= settings.sineAmplitude + 1e-4f);
        CHECK(std::abs(sineWaveHeight(doubled, xz, time) - 2.0f * height) < 1e-4f);
        CHECK(sineWaveHeight(off, xz, time) == 0.0f);
        CHECK(std::abs(sineWaveHeight(settings, xz, time + 1.0f / 60.0f) - height) < 0.05f);
        CHECK(std::abs(sineWaveHeight(settings, xz + glm::vec2(0.1f, 0.0f), time) - height) < 0.05f);
    }
    // The waves must really interfere, not cancel out.
    CHECK(highest > 0.4f);
    CHECK(lowest < -0.4f);

    // Flat at the rim of the drawn plane.
    CHECK(sineWaveHeight(settings, glm::vec2(kWaterHalfSize, 0.0f), 3.0f) == 0.0f);

    // With the default settings the sea stays below everything that has to keep dry: the grass at 2.6,
    // the lowest camera at 2 and the tunnel floors, 2 below rails that are nowhere lower than 5.
    const WaterSettings standard;
    const float chop = 0.6f * standard.heightMapStrength; // the brightest crest of the height maps
    float crest = 0.0f;
    for (int i = 0; i < 40000; ++i) {
        const float s = static_cast<float>(i);
        const glm::vec2 xz(std::fmod(s * 7.31f, 300.0f) - 150.0f, std::fmod(s * 3.17f, 300.0f) - 150.0f);
        crest = std::max(crest, sineWaveHeight(standard, xz, s * 0.05f));
    }
    CHECK(crest > 0.7f); // but it is no pond
    CHECK(crest + chop < 2.0f);

    // A storm raises the waves, for the picture and for what floats alike, but not over the grass.
    WaterSettings stormy;
    stormy.storm = 1.0f;
    CHECK(sineWaveHeight(stormy, {10.0f, 20.0f}, 3.0f) / sineWaveHeight(standard, {10.0f, 20.0f}, 3.0f) > 1.2f);
    CHECK(stormy.swell() + 0.6f * stormy.chop() < 2.6f);
    return 0;
}
