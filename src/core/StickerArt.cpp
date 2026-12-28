#include "core/StickerArt.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <functional>

namespace stickerart {

namespace {

using glm::vec2;
using glm::vec3;

constexpr float kPi = 3.14159265f;

vec3 hex(unsigned rgb)
{
    return vec3(static_cast<float>(rgb >> 16 & 255u), static_cast<float>(rgb >> 8 & 255u), static_cast<float>(rgb & 255u)) / 255.0f;
}

// Signed distances, negative inside.
float disc(vec2 p, vec2 center, float radius) { return glm::distance(p, center) - radius; }

float bar(vec2 p, vec2 a, vec2 b, float radius)
{
    const vec2 along = b - a;
    const float t = glm::clamp(glm::dot(p - a, along) / glm::dot(along, along), 0.0f, 1.0f);
    return glm::distance(p, a + t * along) - radius;
}

float polygon(vec2 p, const std::vector<vec2>& corners)
{
    float d = 1e9f;
    bool inside = false;
    for (size_t i = 0, j = corners.size() - 1; i < corners.size(); j = i++) {
        const vec2 a = corners[i], b = corners[j];
        d = std::min(d, bar(p, a, b, 0.0f));
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x)
            inside = !inside;
    }
    return inside ? -d : d;
}

std::vector<vec2> starCorners(int rays, float outer, float inner)
{
    std::vector<vec2> corners;
    for (int i = 0; i < 2 * rays; ++i) {
        const float a = kPi * (0.5f + static_cast<float>(i) / static_cast<float>(rays));
        corners.push_back((i % 2 ? inner : outer) * vec2(std::cos(a), std::sin(a)));
    }
    return corners;
}

std::vector<vec2> heartCorners()
{
    std::vector<vec2> corners;
    for (int i = 0; i < 64; ++i) {
        const float a = 2.0f * kPi * static_cast<float>(i) / 64.0f;
        const float s = std::sin(a);
        corners.push_back(0.044f * vec2(16.0f * s * s * s, 13.0f * std::cos(a) - 5.0f * std::cos(2.0f * a) - 2.0f * std::cos(3.0f * a) - std::cos(4.0f * a) + 2.0f));
    }
    return corners;
}

// A shape with one colour; the later ones lie on top.
struct Layer {
    std::function<float(vec2)> distance;
    vec3 color;
};
struct Design {
    std::string name;
    std::vector<Layer> layers; // the first one is the outline that the border follows
};

const vec3 kInk = hex(0x1B1230);

std::vector<Design> makeDesigns()
{
    const std::vector<vec2> star = starCorners(5, 0.80f, 0.40f);
    const std::vector<vec2> sun = starCorners(12, 0.80f, 0.58f);
    const std::vector<vec2> heart = heartCorners();
    const std::vector<vec2> bolt{{0.18f, 0.80f}, {-0.46f, -0.08f}, {-0.06f, -0.08f}, {-0.22f, -0.80f}, {0.48f, 0.16f}, {0.08f, 0.16f}, {0.40f, 0.80f}};
    const std::vector<vec2> tail{{0.34f, 0.0f}, {0.80f, 0.40f}, {0.68f, 0.0f}, {0.80f, -0.40f}};
    const std::vector<vec2> fin{{-0.20f, 0.30f}, {0.16f, 0.62f}, {0.20f, 0.20f}};

    const auto grown = [](std::function<float(vec2)> shape, float by) { return [shape = std::move(shape), by](vec2 p) { return shape(p) - by; }; };
    const auto of = [](std::vector<vec2> corners) { return [corners = std::move(corners)](vec2 p) { return polygon(p, corners); }; };
    // The usual three layers: ink around a colour, and a lighter tone towards the upper left.
    const auto inked = [&](const std::string& name, const std::function<float(vec2)>& shape, vec3 color, vec3 light) {
        return Design{name, {{shape, kInk}, {grown(shape, -0.06f), color},
                             {[shape](vec2 p) { return std::max(shape(p) + 0.12f, 0.10f - shape(p - vec2(0.10f, -0.12f)) - 0.18f); }, light}}};
    };

    const auto smile = [](vec2 p) { return std::max(std::abs(disc(p, {0.0f, 0.0f}, 0.42f)) - 0.055f, p.y + 0.08f); };
    const auto anchor = [](vec2 p) {
        float d = std::abs(disc(p, {0.0f, 0.55f}, 0.14f)) - 0.065f;
        d = std::min(d, bar(p, {0.0f, 0.40f}, {0.0f, -0.62f}, 0.075f));
        d = std::min(d, bar(p, {-0.28f, 0.22f}, {0.28f, 0.22f}, 0.07f));
        d = std::min(d, std::max(std::abs(disc(p, {0.0f, -0.08f}, 0.54f)) - 0.075f, p.y + 0.22f));
        for (const float side : {-1.0f, 1.0f})
            d = std::min(d, polygon(p, {{side * 0.70f, -0.02f}, {side * 0.36f, -0.20f}, {side * 0.68f, -0.40f}}));
        return d;
    };
    const auto skull = [](vec2 p) { return std::min(disc(p, {0.0f, 0.16f}, 0.60f), bar(p, {-0.20f, -0.46f}, {0.20f, -0.46f}, 0.20f)); };
    const auto fish = [tail, fin](vec2 p) {
        const vec2 q = (p - vec2(-0.14f, 0.0f)) / vec2(1.0f, 0.68f);
        return std::min({(glm::length(q) - 0.60f) * 0.72f, polygon(p, tail) - 0.03f, polygon(p, fin) - 0.03f});
    };

    std::vector<Design> designs;
    designs.push_back(inked("star", [star](vec2 p) { return polygon(p, star) - 0.05f; }, hex(0xFFC531), hex(0xFFE58A)));
    designs.push_back(inked("heart", of(heart), hex(0xE8344E), hex(0xFF8A95)));
    designs.push_back(inked("bolt", [bolt](vec2 p) { return polygon(p, bolt) - 0.04f; }, hex(0x27C4D9), hex(0xA5F0F2)));

    Design face = inked("smile", [](vec2 p) { return disc(p, {0.0f, 0.0f}, 0.78f); }, hex(0xFFC531), hex(0xFFE58A));
    face.layers.push_back({[](vec2 p) { return std::min(bar(p, {-0.24f, 0.16f}, {-0.24f, 0.30f}, 0.085f), bar(p, {0.24f, 0.16f}, {0.24f, 0.30f}, 0.085f)); }, kInk});
    face.layers.push_back({smile, kInk});
    designs.push_back(face);

    designs.push_back({"anchor", {{[](vec2 p) { return disc(p, {0.0f, 0.0f}, 0.84f); }, kInk}, {[](vec2 p) { return disc(p, {0.0f, 0.0f}, 0.78f); }, hex(0x2F6FC4)},
                                  {anchor, hex(0xFFF4DC)}}});

    Design bones{"skull", {{skull, kInk}, {grown(skull, -0.06f), hex(0xFFF4DC)}}};
    bones.layers.push_back({[](vec2 p) { return std::min(disc(p, {-0.24f, 0.10f}, 0.17f), disc(p, {0.24f, 0.10f}, 0.17f)); }, kInk});
    bones.layers.push_back({[](vec2 p) { return polygon(p, {{0.0f, -0.06f}, {-0.08f, -0.22f}, {0.08f, -0.22f}}); }, kInk});
    bones.layers.push_back({[](vec2 p) { return std::min({bar(p, {-0.14f, -0.44f}, {-0.14f, -0.62f}, 0.025f), bar(p, {0.0f, -0.44f}, {0.0f, -0.62f}, 0.025f),
                                                          bar(p, {0.14f, -0.44f}, {0.14f, -0.62f}, 0.025f)}); }, kInk});
    designs.push_back(bones);

    Design swimmer{"fish", {{fish, kInk}, {grown(fish, -0.06f), hex(0xFF7A3C)}}};
    swimmer.layers.push_back({[fish](vec2 p) { return std::max(fish(p) + 0.06f, std::min(std::abs(p.x + 0.12f), std::abs(p.x - 0.20f)) - 0.065f); }, hex(0xFFF4DC)});
    swimmer.layers.push_back({[](vec2 p) { return disc(p, {-0.46f, 0.08f}, 0.11f); }, hex(0xFFFFFF)});
    swimmer.layers.push_back({[](vec2 p) { return disc(p, {-0.48f, 0.08f}, 0.06f); }, kInk});
    designs.push_back(swimmer);

    Design day{"sun", {{[sun](vec2 p) { return polygon(p, sun) - 0.03f; }, kInk}, {[sun](vec2 p) { return polygon(p, sun) + 0.03f; }, hex(0xFF7A3C)},
                       {[](vec2 p) { return disc(p, {0.0f, 0.0f}, 0.46f); }, hex(0xFFC531)}}};
    designs.push_back(day);
    return designs;
}

const std::vector<Design>& designs()
{
    static const std::vector<Design> all = makeDesigns();
    return all;
}

} // namespace

const std::vector<std::string>& names()
{
    static const std::vector<std::string> all = [] {
        std::vector<std::string> result;
        for (const Design& design : designs())
            result.push_back(design.name);
        return result;
    }();
    return all;
}

Image draw(const std::string& name, int size)
{
    const auto design = std::find_if(designs().begin(), designs().end(), [&](const Design& d) { return d.name == name; });
    if (design == designs().end() || size <= 0)
        return {};
    constexpr float kBorder = 0.10f;
    const float pixel = 2.0f / static_cast<float>(size);
    const auto covers = [pixel](float distance) { return glm::clamp(0.5f - distance / pixel, 0.0f, 1.0f); };
    Image image{size, std::vector<std::uint8_t>(4 * static_cast<size_t>(size) * static_cast<size_t>(size))};
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const vec2 p = pixel * (vec2(x, y) + 0.5f) - 1.0f;
            vec3 color(1.0f);
            for (const Layer& layer : design->layers)
                color = glm::mix(color, layer.color, covers(layer.distance(p)));
            std::uint8_t* out = &image.rgba[4 * (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x))];
            for (int c = 0; c < 3; ++c)
                out[c] = static_cast<std::uint8_t>(255.0f * color[c] + 0.5f);
            out[3] = static_cast<std::uint8_t>(255.0f * covers(design->layers.front().distance(p) - kBorder) + 0.5f);
        }
    }
    return image;
}

Image fit(const std::uint8_t* rgba, int width, int height, int mostPixels)
{
    if (!rgba || width <= 0 || height <= 0 || mostPixels < 8)
        return {};
    const int longer = std::max(width, height);
    const int inner = std::min(longer, mostPixels - 4);
    const int size = inner + 4; // a transparent edge, or the border of the texture would be smeared over the train
    const float scale = static_cast<float>(longer) / static_cast<float>(inner); // pixels of the picture for one of the sticker
    Image image{size, std::vector<std::uint8_t>(4 * static_cast<size_t>(size) * static_cast<size_t>(size), 255)};
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            // The mean over the pixels below this one, weighted with their alpha.
            const vec2 from = (vec2(x, y) - 0.5f * static_cast<float>(size)) * scale + 0.5f * vec2(width, height);
            const int x0 = static_cast<int>(std::floor(from.x + 0.01f)), x1 = std::max(static_cast<int>(std::floor(from.x + scale - 0.01f)), x0);
            const int y0 = static_cast<int>(std::floor(from.y + 0.01f)), y1 = std::max(static_cast<int>(std::floor(from.y + scale - 0.01f)), y0);
            float sum[4] = {};
            for (int j = std::max(y0, 0); j <= std::min(y1, height - 1); ++j) {
                for (int i = std::max(x0, 0); i <= std::min(x1, width - 1); ++i) {
                    const std::uint8_t* in = rgba + 4 * (static_cast<size_t>(j) * static_cast<size_t>(width) + static_cast<size_t>(i));
                    for (int c = 0; c < 3; ++c)
                        sum[c] += static_cast<float>(in[c]) * static_cast<float>(in[3]);
                    sum[3] += static_cast<float>(in[3]);
                }
            }
            std::uint8_t* out = &image.rgba[4 * (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x))];
            if (sum[3] > 0.0f) {
                for (int c = 0; c < 3; ++c)
                    out[c] = static_cast<std::uint8_t>(std::min(sum[c] / sum[3] + 0.5f, 255.0f));
            }
            out[3] = static_cast<std::uint8_t>(sum[3] / static_cast<float>((x1 - x0 + 1) * (y1 - y0 + 1)) + 0.5f);
        }
    }
    return image;
}

} // namespace stickerart
