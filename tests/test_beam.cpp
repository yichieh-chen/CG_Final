#include "check.h"
#include "render/LightBeam.h"

#include <cmath>
#include <vector>

namespace {

bool close(float a, float b, float tolerance)
{
    return std::abs(a - b) < tolerance;
}

// Angle between two directions as seen from above.
float turn(const glm::vec3& from, const glm::vec3& to)
{
    return std::atan2(from.x * to.z - from.z * to.x, from.x * to.x + from.z * to.z);
}

} // namespace

int main()
{
    const std::vector<glm::vec3> lamps{{0.0f, 49.0f, 0.0f}, {-190.0f, 33.0f, -120.0f}, {5.0f, 20.0f, 90.0f}};
    CHECK(LightBeam::turned({}, 1.0f).empty());

    constexpr float kStep = 0.05f;
    for (int i = 0; i < 400; ++i) {
        const float time = kStep * static_cast<float>(i);
        const std::vector<Beam> now = LightBeam::turned(lamps, time);
        const std::vector<Beam> next = LightBeam::turned(lamps, time + kStep);
        CHECK(now.size() == lamps.size());
        std::vector<float> turned;
        for (size_t k = 0; k < now.size(); ++k) {
            CHECK(now[k].lamp == lamps[k]);
            CHECK(close(glm::length(now[k].axis), 1.0f, 1e-4f));
            CHECK(close(now[k].axis.y / std::hypot(now[k].axis.x, now[k].axis.z), -0.045f, 1e-4f));
            turned.push_back(turn(now[k].axis, next[k].axis));
        }
        CHECK(close(turned[0], 3.14159265f / 3.0f * kStep, 1e-3f)); // half a turn in 3 s
        for (size_t k = 1; k < turned.size(); ++k)
            CHECK(std::abs(turned[k] - turned[k - 1]) > 0.1f * kStep); // neighbours never keep step
    }

    // More lighthouses than the shaders have room for do no harm.
    CHECK(LightBeam::turned(std::vector<glm::vec3>(9, glm::vec3(1.0f)), 0.0f).size() == 4);
    return 0;
}
