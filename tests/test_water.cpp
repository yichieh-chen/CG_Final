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
    return 0;
}
