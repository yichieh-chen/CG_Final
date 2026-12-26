#include "app/WindowIcon.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <vector>

namespace {

constexpr glm::vec4 kInk(0.11f, 0.06f, 0.14f, 1.0f);
constexpr glm::vec4 kRed(0.86f, 0.16f, 0.20f, 1.0f);
constexpr glm::vec4 kGold(1.0f, 0.80f, 0.22f, 1.0f);
constexpr glm::vec4 kFoam(1.0f, 0.96f, 0.87f, 1.0f);
constexpr glm::vec4 kSea(0.16f, 0.62f, 0.68f, 1.0f);

// p goes from 0 to 1, from the top left.
glm::vec4 colorAt(const glm::vec2& p)
{
    const auto disc = [&p](float radius) { return glm::distance(p, glm::vec2(0.5f, 0.5f)) < radius; };
    const auto chimney = [&p](float border) { return std::abs(p.x - 0.5f) < 0.07f + border && p.y > 0.13f - border && p.y < 0.5f; };
    const glm::vec4 sky(glm::mix(glm::vec3(0.36f, 0.16f, 0.52f), glm::vec3(1.0f, 0.55f, 0.32f), p.y / 0.8f), 1.0f);
    if (glm::length(glm::max(glm::abs(p - 0.5f) - 0.28f, 0.0f)) > 0.22f) // a round corner
        return {glm::vec3(sky), 0.0f};
    const float wave = 0.74f + 0.04f * std::sin(12.6f * p.x);
    if (p.y > wave)
        return p.y > wave + 0.06f ? kSea : kFoam;
    if (disc(0.18f))
        return disc(0.13f) ? kGold : kInk;
    if (disc(0.29f) || chimney(0.0f))
        return kRed;
    return disc(0.34f) || chimney(0.05f) ? kInk : sky;
}

std::vector<unsigned char> drawIcon(int size)
{
    constexpr int kSamples = 4; // in both directions
    std::vector<unsigned char> pixels;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            glm::vec4 sum(0.0f);
            for (int i = 0; i < kSamples * kSamples; ++i) {
                const glm::vec2 inside(static_cast<float>(i % kSamples) + 0.5f, static_cast<float>(i / kSamples) + 0.5f);
                sum += colorAt((glm::vec2(x, y) + inside / static_cast<float>(kSamples)) / static_cast<float>(size));
            }
            for (int c = 0; c < 4; ++c)
                pixels.push_back(static_cast<unsigned char>(255.0f * sum[c] / static_cast<float>(kSamples * kSamples) + 0.5f));
        }
    }
    return pixels;
}

} // namespace

void setWindowIcon(GLFWwindow* window)
{
    constexpr std::array<int, 5> kSizes = {16, 24, 32, 48, 64};
    std::array<std::vector<unsigned char>, kSizes.size()> pixels; // GLFW copies them
    std::array<GLFWimage, kSizes.size()> images{};
    for (size_t i = 0; i < kSizes.size(); ++i) {
        pixels[i] = drawIcon(kSizes[i]);
        images[i] = {kSizes[i], kSizes[i], pixels[i].data()};
    }
    glfwSetWindowIcon(window, static_cast<int>(images.size()), images.data());
}
