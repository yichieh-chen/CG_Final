#include "core/Noise.h"

#include "core/Rng.h"

#include <cmath>

namespace {

float lattice(int x, int y, int z, unsigned seed)
{
    const std::uint32_t h = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(y) * 19349663u
                          ^ static_cast<std::uint32_t>(z) * 83492791u ^ seed * 2654435761u;
    return Rng(h).uniform() * 2.0f - 1.0f;
}

} // namespace

float valueNoise(const glm::vec3& p, unsigned seed)
{
    const glm::vec3 cell = glm::floor(p);
    const glm::vec3 f = p - cell;
    const glm::vec3 w = f * f * f * (f * (f * 6.0f - 15.0f) + 10.0f);
    const glm::ivec3 i(cell);
    const auto row = [&](int y, int z) {
        return glm::mix(lattice(i.x, i.y + y, i.z + z, seed), lattice(i.x + 1, i.y + y, i.z + z, seed), w.x);
    };
    return glm::mix(glm::mix(row(0, 0), row(1, 0), w.y), glm::mix(row(0, 1), row(1, 1), w.y), w.z);
}

float fractalNoise(glm::vec3 p, int octaves, unsigned seed)
{
    float sum = 0.0f;
    float total = 0.0f;
    float amplitude = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * valueNoise(p, seed + static_cast<unsigned>(i));
        total += amplitude;
        amplitude *= 0.5f;
        p = p * 2.0f + glm::vec3(17.3f, 5.1f, 9.7f); // keeps octaves from sharing lattice points
    }
    return total > 0.0f ? sum / total : 0.0f;
}
