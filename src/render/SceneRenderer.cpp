#include "render/SceneRenderer.h"

#include "core/Frustum.h"
#include "render/FocusArea.h"
#include "render/LightBeam.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

constexpr int kHeadlightShadowSize = 512;
constexpr int kHeadlightShadowInterval = 3; // frames
constexpr float kNearShadowEdge = 0.88f; // where the near map starts to fade into the far one; as in scene.frag
constexpr float kShadowReach = 250.0f; // how far behind its box a shadow map still works
constexpr float kHighest = 70.0f; // of what casts shadows
// Everything that the start scene contains, for the far shadow map.
const glm::vec3 kSceneLo(-240.0f, kSeaFloorY, -245.0f);
const glm::vec3 kSceneHi(215.0f, kHighest, 165.0f);
constexpr int kRockTextureSize = 256;
constexpr int kCookieSize = 512;
constexpr int kCaveTextureSize = 512;
constexpr float kCaveTile = 9.0f;   // side of the square that the texture covers, in world units
constexpr float kCaveDepth = 0.75f; // from the highest stone to the bottom of the cracks

constexpr int kStillFrames = 20; // before a caster counts as standing still
constexpr float kDeepWater = 8.0f; // deeper than any wave trough

enum TextureUnit { kCausticsUnit, kShadowUnit, kRockUnit, kCookieUnit, kNearShadowUnit, kHeadlightShadowUnit, kCaveUnit, kPictureUnit };

float hash(int x, int y, int seed)
{
    auto h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u
           + static_cast<std::uint32_t>(seed) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

float smooth(float edge0, float edge1, float x)
{
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Value noise with the given integer period, for u, v in 0..1.
float tilingNoise(float u, float v, int period, int seed)
{
    const float x = u * static_cast<float>(period);
    const float y = v * static_cast<float>(period);
    const int ix = static_cast<int>(x);
    const int iy = static_cast<int>(y);
    const float fx = smooth(0.0f, 1.0f, x - static_cast<float>(ix));
    const float fy = smooth(0.0f, 1.0f, y - static_cast<float>(iy));
    const auto corner = [&](int dx, int dy) { return hash((ix + dx) % period, (iy + dy) % period, seed); };
    return glm::mix(glm::mix(corner(0, 0), corner(1, 0), fx), glm::mix(corner(0, 1), corner(1, 1), fx), fy);
}

// Chipped stone: each cell is a tilted facet, with fine grain on top.
float rockHeight(float u, float v)
{
    constexpr int cells = 6;
    const float x = u * cells;
    const float y = v * cells;
    const int ix = static_cast<int>(x);
    const int iy = static_cast<int>(y);
    float best = 1e9f;
    float height = 0.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int cx = (ix + dx + cells) % cells;
            const int cy = (iy + dy + cells) % cells;
            const glm::vec2 toPoint(x - static_cast<float>(ix + dx) - hash(cx, cy, 1), y - static_cast<float>(iy + dy) - hash(cx, cy, 2));
            const float distance2 = glm::dot(toPoint, toPoint);
            if (distance2 < best) {
                best = distance2;
                const glm::vec2 tilt(hash(cx, cy, 3) - 0.5f, hash(cx, cy, 4) - 0.5f);
                height = 0.6f * hash(cx, cy, 5) + 1.3f * glm::dot(tilt, toPoint);
            }
        }
    }
    return height + 0.35f * tilingNoise(u, v, 8, 6) + 0.18f * tilingNoise(u, v, 24, 7) + 0.08f * tilingNoise(u, v, 64, 8);
}

// Stones of all shapes with cracks between them: cells around scattered points, each a face that leans
// a little at a height of its own. 0 is the bottom of the deepest crack, 1 the highest stone.
float caveHeight(float u, float v)
{
    constexpr int cells = 5;
    // Bent coordinates keep the edges of the stones from being straight.
    const float x = u * cells + 0.35f * (tilingNoise(u, v, 12, 21) - 0.5f);
    const float y = v * cells + 0.35f * (tilingNoise(u, v, 12, 22) - 0.5f);
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    float nearest = 1e9f, second = 1e9f;
    float face = 0.0f;
    glm::vec2 toNearest(0.0f), toSecond(0.0f);
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const int cx = (ix + dx + 2 * cells) % cells;
            const int cy = (iy + dy + 2 * cells) % cells;
            const glm::vec2 toPoint(static_cast<float>(ix + dx) + 0.1f + 0.8f * hash(cx, cy, 23) - x, static_cast<float>(iy + dy) + 0.1f + 0.8f * hash(cx, cy, 24) - y);
            const float distance = glm::length(toPoint);
            if (distance < nearest) {
                second = nearest;
                toSecond = toNearest;
                nearest = distance;
                toNearest = toPoint;
                const glm::vec2 tilt(hash(cx, cy, 25) - 0.5f, hash(cx, cy, 26) - 0.5f);
                face = 0.62f + 0.33f * hash(cx, cy, 27) - 0.42f * glm::dot(tilt, toPoint);
            } else if (distance < second) {
                second = distance;
                toSecond = toPoint;
            }
        }
    }
    // Distance to the edge between the two nearest points.
    const float apart = std::max(glm::distance(toNearest, toSecond), 1e-3f);
    const float inside = 0.5f * (second * second - nearest * nearest) / apart;
    face -= 0.05f * tilingNoise(u, v, 40, 28) + 0.09f * smooth(0.60f, 0.75f, tilingNoise(u, v, 20, 29)); // pits
    const float crack = 0.14f * tilingNoise(u, v, 48, 30);
    return glm::clamp(glm::mix(crack, face, smooth(0.02f, 0.13f, inside)), 0.0f, 1.0f);
}

// Tangent-space normal in rgb, height in a.
Texture makeCaveTexture()
{
    constexpr int size = kCaveTextureSize;
    std::vector<float> heights(static_cast<size_t>(size) * size);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x)
            heights[static_cast<size_t>(y) * size + x] = caveHeight((static_cast<float>(x) + 0.5f) / size, (static_cast<float>(y) + 0.5f) / size);
    }
    const auto at = [&](int x, int y) {
        return heights[static_cast<size_t>((y + size) % size) * size + static_cast<size_t>((x + size) % size)];
    };
    constexpr float texel = kCaveTile / static_cast<float>(size);
    std::vector<std::uint8_t> pixels(heights.size() * 4);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const glm::vec3 n = glm::normalize(glm::vec3(kCaveDepth * (at(x - 1, y) - at(x + 1, y)) / (2.0f * texel),
                                                         kCaveDepth * (at(x, y - 1) - at(x, y + 1)) / (2.0f * texel), 1.0f));
            std::uint8_t* pixel = &pixels[(static_cast<size_t>(y) * size + x) * 4];
            for (int c = 0; c < 3; ++c)
                pixel[c] = static_cast<std::uint8_t>((n[c] * 0.5f + 0.5f) * 255.0f + 0.5f);
            pixel[3] = static_cast<std::uint8_t>(at(x, y) * 255.0f + 0.5f);
        }
    }
    Texture texture = Texture::empty2D(size, size, GL_RGBA8, GL_LINEAR, GL_REPEAT);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    return texture;
}

Texture makeRockNormalTexture()
{
    constexpr int size = kRockTextureSize;
    std::vector<float> heights(static_cast<size_t>(size) * size);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x)
            heights[static_cast<size_t>(y) * size + x] = rockHeight(static_cast<float>(x) / size, static_cast<float>(y) / size);
    }
    const auto at = [&](int x, int y) {
        return heights[static_cast<size_t>((y + size) % size) * size + static_cast<size_t>((x + size) % size)];
    };
    std::vector<std::uint8_t> pixels(heights.size() * 4);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const glm::vec3 n = glm::normalize(glm::vec3(8.0f * (at(x - 1, y) - at(x + 1, y)), 8.0f * (at(x, y - 1) - at(x, y + 1)), 1.0f));
            std::uint8_t* pixel = &pixels[(static_cast<size_t>(y) * size + x) * 4];
            for (int c = 0; c < 3; ++c)
                pixel[c] = static_cast<std::uint8_t>((n[c] * 0.5f + 0.5f) * 255.0f + 0.5f);
            pixel[3] = 255;
        }
    }
    Texture texture = Texture::empty2D(size, size, GL_RGBA8, GL_LINEAR, GL_REPEAT);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    return texture;
}

// Signed distances, negative inside.
float toBox(const glm::vec2& p, const glm::vec2& center, const glm::vec2& half)
{
    const glm::vec2 d = glm::abs(p - center) - half;
    return glm::length(glm::max(d, glm::vec2(0.0f))) + std::min(std::max(d.x, d.y), 0.0f);
}

float toDisc(const glm::vec2& p, const glm::vec2& center, float radius)
{
    return glm::distance(p, center) - radius;
}

// The side view of a steam engine as a sign for the unit disc: few, bold shapes that are still
// readable when the picture lies flat on the track.
float toEngine(const glm::vec2& p)
{
    float d = std::max(toBox(p, {-0.42f, 0.08f}, {0.20f, 0.29f}), -toBox(p, {-0.42f, 0.17f}, {0.10f, 0.10f})); // cab and window
    for (const float part : {
             toBox(p, {-0.42f, 0.41f}, {0.27f, 0.045f}),                                 // roof
             toBox(p, {0.12f, -0.04f}, {0.42f, 0.17f}), toDisc(p, {0.54f, -0.04f}, 0.17f), // boiler
             toDisc(p, {0.06f, 0.14f}, 0.115f),                                          // dome
             toBox(p, {0.40f, 0.23f}, {0.065f, 0.14f}), toBox(p, {0.40f, 0.36f}, {0.125f, 0.04f}), // chimney
             toBox(p, {0.0f, -0.24f}, {0.62f, 0.07f}),                                   // frame
             std::max({0.848f * (p.x - 0.60f) + 0.530f * (p.y + 0.18f), 0.60f - p.x, -0.50f - p.y}), // cowcatcher
             toDisc(p, {0.30f, 0.56f}, 0.085f), toDisc(p, {0.10f, 0.64f}, 0.12f),        // steam
         })
        d = std::min(d, part);
    for (const glm::vec3 wheel : {glm::vec3(-0.40f, -0.36f, 0.19f), glm::vec3(0.02f, -0.38f, 0.16f), glm::vec3(0.38f, -0.38f, 0.16f)}) {
        constexpr float kGap = 0.045f; // of light around the wheel
        const float rim = toDisc(p, glm::vec2(wheel), wheel.z);
        d = std::min(std::max(d, kGap - rim), std::max(rim, -toDisc(p, glm::vec2(wheel), 0.3f * wheel.z)));
    }
    return d;
}

// Light cookie: the distance to the outline of the sign instead of the sign itself. The shader draws
// the edge where the value is 0.5, so that it is sharp from near and far.
Texture makeHeadlightCookie()
{
    constexpr float kReach = 0.25f; // distance at which the value ends, in radii of the spot
    std::vector<std::uint8_t> pixels(static_cast<size_t>(kCookieSize) * kCookieSize);
    for (int y = 0; y < kCookieSize; ++y) {
        for (int x = 0; x < kCookieSize; ++x) {
            const glm::vec2 p = glm::vec2(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) * (2.0f / kCookieSize) - 1.0f;
            const float value = glm::clamp(0.5f + 0.5f * toEngine(p) / kReach, 0.0f, 1.0f);
            pixels[static_cast<size_t>(y) * kCookieSize + x] = static_cast<std::uint8_t>(value * 255.0f + 0.5f);
        }
    }
    Texture texture = Texture::empty2D(kCookieSize, kCookieSize, GL_R8, GL_LINEAR, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kCookieSize, kCookieSize, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    return texture;
}

glm::vec3 anyPerpendicularUp(const glm::vec3& direction)
{
    return std::abs(direction.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
}

// Smallest orthographic box around lo..hi as seen from the sun, moved in whole texels
// so that shadow edges do not crawl when the box moves. It is deeper than needed, for
// tall things near the edge whose shadows leave the box.
glm::mat4 fitLightMatrix(const glm::vec3& sunDirection, const glm::vec3& lo, const glm::vec3& hi, int mapSize, float& texelWorld)
{
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0f), -sunDirection, anyPerpendicularUp(sunDirection));
    glm::vec3 boxLo(1e9f);
    glm::vec3 boxHi(-1e9f);
    for (int corner = 0; corner < 8; ++corner) {
        const glm::vec3 p(corner & 1 ? hi.x : lo.x, corner & 2 ? hi.y : lo.y, corner & 4 ? hi.z : lo.z);
        const glm::vec3 q(view * glm::vec4(p, 1.0f));
        boxLo = glm::min(boxLo, q);
        boxHi = glm::max(boxHi, q);
    }
    const float extent = std::ceil(std::max(boxHi.x - boxLo.x, boxHi.y - boxLo.y));
    texelWorld = extent / static_cast<float>(mapSize);
    const glm::vec2 center = glm::floor(0.5f * glm::vec2(boxLo + boxHi) / texelWorld) * texelWorld;
    const float half = 0.5f * extent;
    return glm::ortho(center.x - half, center.x + half, center.y - half, center.y + half, -boxHi.z - 1.0f, -boxLo.z + kShadowReach) * view;
}

// Where an item lies in the square that a sun matrix covers: its nearest and its farthest point
// from the middle, 1 = on the edge. An item throws its shadow on the same place of the square.
glm::vec2 extentInMap(const glm::mat4& lightMatrix, const RenderItem& item)
{
    if (item.instanced) // may be anywhere
        return {0.0f, 1e9f};
    const BoundingSphere sphere = transformSphere(item.model, item.mesh->boundsCenter(), item.mesh->boundsRadius());
    const glm::vec4 center = lightMatrix * glm::vec4(sphere.center, 1.0f);
    const float scale = glm::length(glm::vec3(lightMatrix[0][0], lightMatrix[1][0], lightMatrix[2][0]));
    const float distance = std::max(std::abs(center.x), std::abs(center.y));
    return {distance - scale * sphere.radius, distance + scale * sphere.radius};
}

// Lets a shader compare against the map, with filtered results.
void useAsShadowMap(const Texture& depth)
{
    glBindTexture(GL_TEXTURE_2D, depth.id());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}

// Same key = same shadow. FNV-1a over what decides the shape.
std::uint64_t casterKey(const RenderItem& item)
{
    std::uint64_t key = 14695981039346656037ull;
    const auto add = [&key](std::uint32_t value) { key = (key ^ value) * 1099511628211ull; };
    add(static_cast<std::uint32_t>(item.mesh->revision()));
    add(static_cast<std::uint32_t>(item.mesh->revision() >> 32));
    add(item.instanced ? 1u : 0u);
    if (!item.instanced) {
        std::uint32_t bits[16];
        std::memcpy(bits, &item.model[0][0], sizeof(bits));
        for (const std::uint32_t value : bits)
            add(value);
    }
    return key;
}

} // namespace

SceneRenderer::SceneRenderer()
    : m_sceneShader("scene.vert", "scene.frag"), m_shadowShader("shadow.vert", "shadow.frag"),
      m_headlightShadow(kHeadlightShadowSize, kHeadlightShadowSize, {}, GL_DEPTH_COMPONENT24),
      m_rockNormal(makeRockNormalTexture()), m_caveRelief(makeCaveTexture()),
      m_headlightCookie(makeHeadlightCookie())
{
    constexpr unsigned char kWhite[4] = {255, 255, 255, 255};
    m_noPicture = Texture::fromPixels(kWhite, 1, 1);
    useAsShadowMap(m_headlightShadow.depth());
}

void SceneRenderer::SunShadow::resize(int size)
{
    if (size == map.width())
        return;
    map = Framebuffer(size, size, {}, GL_DEPTH_COMPONENT24);
    still = Framebuffer(size, size, {}, GL_DEPTH_COMPONENT24);
    stillMatrix = glm::mat4(0.0f); // nothing is drawn yet
    useAsShadowMap(map.depth());
}

void SceneRenderer::drawItem(const RenderItem& item)
{
    if (item.instanced)
        item.mesh->drawInstanced();
    else
        item.mesh->draw(item.model, item.tint);
    ++m_stats.drawCalls;
    m_stats.triangles += static_cast<long long>(item.mesh->triangleCount()) * (item.instanced ? item.mesh->instanceCount() : 1);
}

void SceneRenderer::drawCaster(const RenderItem& item, bool swaying)
{
    m_shadowShader.set("uDissolve", item.dissolve);
    m_shadowShader.set("uSway", item.sways && swaying ? 1 : 0);
    m_shadowShader.set("uCrown", item.crown);
    drawItem(item);
}

bool SceneRenderer::isCached(const RenderItem& item) const
{
    return item.dissolve == 0.0f && m_cachedCasters.count(casterKey(item)) > 0;
}

bool SceneRenderer::updateStillCasters(const std::vector<const RenderItem*>& casters)
{
    std::unordered_map<std::uint64_t, int> ages;
    bool changed = false;
    for (const RenderItem* item : casters) {
        if (item->dissolve > 0.0f)
            continue;
        const std::uint64_t key = casterKey(*item);
        const auto known = m_casterAges.find(key);
        const int age = known == m_casterAges.end() ? 0 : std::min(known->second + 1, kStillFrames);
        ages[key] = age;
        changed = changed || (age == kStillFrames && m_cachedCasters.count(key) == 0);
    }
    for (const std::uint64_t key : m_cachedCasters)
        changed = changed || ages.count(key) == 0;
    m_casterAges = std::move(ages);
    if (changed) {
        m_cachedCasters.clear();
        for (const auto& [key, age] : m_casterAges) {
            if (age == kStillFrames)
                m_cachedCasters.insert(key);
        }
    }
    return changed;
}

void SceneRenderer::renderSunShadow(SunShadow& shadow, const SunShadow* finer, const std::vector<const RenderItem*>& casters,
                                    bool stillChanged)
{
    m_shadowShader.set("uLightMatrix", shadow.matrix);
    // Trees sway only in the finer map. In the other one they stay as they are without wind, and cached:
    // nobody sees that far away that a shadow stands still. The scene shader looks up their own shadow accordingly.
    const bool swaying = finer == nullptr && m_windy;
    const auto isStill = [&](const RenderItem& item) { return isCached(item) && !(item.sways && swaying); };
    const auto wanted = [&](const RenderItem& item) { return !frustumCulling || extentInMap(shadow.matrix, item).x < 1.0f; };
    const auto covered = [&](const RenderItem& item) {
        return finer && frustumCulling && extentInMap(finer->matrix, item).y < kNearShadowEdge;
    };
    if (cacheStaticShadows) {
        if (stillChanged || shadow.stillMatrix != shadow.matrix) {
            shadow.stillMatrix = shadow.matrix;
            shadow.still.bind();
            glClear(GL_DEPTH_BUFFER_BIT);
            for (const RenderItem* item : casters) {
                if (isStill(*item) && wanted(*item))
                    drawCaster(*item, swaying);
            }
        }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, shadow.still.id());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, shadow.map.id());
        const int size = shadow.map.width();
        glBlitFramebuffer(0, 0, size, size, 0, 0, size, size, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
        shadow.map.bind();
    } else {
        shadow.map.bind();
        glClear(GL_DEPTH_BUFFER_BIT);
    }
    for (const RenderItem* item : casters) {
        if (!isStill(*item) && wanted(*item) && !covered(*item))
            drawCaster(*item, swaying);
    }
}

// Not every frame: the map stays true for the place it was drawn from, and the lamp has hardly moved since.
void SceneRenderer::updateHeadlightShadow(const std::vector<const RenderItem*>& casters, bool always)
{
    if (!always && ++m_headlightShadowAge < kHeadlightShadowInterval && m_headlightShadowMatrix != glm::mat4(0.0f))
        return;
    m_headlightShadowAge = 0;
    // The near plane lies in front of the locomotive, which would otherwise block its own light.
    // The cone is a little wider than the light, for the frames in between.
    const Headlight& light = m_headlight;
    m_headlightShadowMatrix = glm::perspective(2.0f * light.halfAngle + 0.06f, 1.0f, 1.0f, light.range)
                            * glm::lookAt(light.position, light.position + light.direction, anyPerpendicularUp(light.direction));
    const Frustum frustum(m_headlightShadowMatrix);
    m_shadowShader.set("uLightMatrix", m_headlightShadowMatrix);
    m_headlightShadow.bind();
    glClear(GL_DEPTH_BUFFER_BIT);
    for (const RenderItem* item : casters) {
        const BoundingSphere sphere = transformSphere(item->model, item->mesh->boundsCenter(), item->mesh->boundsRadius());
        if (item->instanced || frustum.intersectsSphere(sphere.center, sphere.radius))
            drawCaster(*item);
    }
}

void SceneRenderer::renderShadowMap(const RenderList& items, const FrameContext& frame)
{
    if (!shadows)
        return;
    const FocusArea focus = focusArea(frame.camera);
    const glm::vec3 lo(focus.center.x - focus.halfSize, kSeaFloorY, focus.center.y - focus.halfSize);
    const glm::vec3 hi(focus.center.x + focus.halfSize, kHighest, focus.center.y + focus.halfSize);
    const int size = frame.budget.shadowSize;
    m_farShadow.resize(size);
    m_nearShadow.resize(size);
    const glm::vec3 middle(frame.seaCenter.x, 0.0f, frame.seaCenter.y);
    m_farShadow.matrix = fitLightMatrix(frame.sunDirection, kSceneLo + middle, kSceneHi + middle, size, m_farShadow.texelWorld);
    m_nearShadow.matrix = fitLightMatrix(frame.sunDirection, lo, hi, size, m_nearShadow.texelWorld);

    std::vector<const RenderItem*> casters;
    for (const RenderItem& item : items) {
        if (item.castShadow && item.mesh && !item.mesh->empty() && item.dissolve < 1.0f && !(item.instanced && item.mesh->instanceCount() == 0))
            casters.push_back(&item);
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE); // foliage is a single layer
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);
    m_shadowShader.use();
    m_shadowShader.set("uTime", frame.time);
    m_shadowShader.set("uMood", frame.mood());

    glEnable(GL_DEPTH_CLAMP); // casters outside the fitted boxes still cast
    bool stillChanged = m_windy != (frame.wind > 0.0f);
    m_windy = frame.wind > 0.0f;
    if (cacheStaticShadows) {
        stillChanged = updateStillCasters(casters) || stillChanged;
    } else {
        m_cachedCasters.clear();
        m_casterAges.clear();
        m_farShadow.stillMatrix = m_nearShadow.stillMatrix = glm::mat4(0.0f); // out of date from now on
    }
    renderSunShadow(m_farShadow, &m_nearShadow, casters, stillChanged);
    renderSunShadow(m_nearShadow, nullptr, casters, stillChanged);
    glDisable(GL_DEPTH_CLAMP);

    if (m_headlight.intensity > 0.0f)
        updateHeadlightShadow(casters, frame.complete);
    glDisable(GL_POLYGON_OFFSET_FILL);
}

void SceneRenderer::draw(const RenderList& items, const PassView& view, const FrameContext& frame, const Texture* caustics)
{
    const glm::mat4 viewProjection = view.projection * view.view;
    glm::vec4 clipPlane = view.clipPlane;
    if (skipDeepWater && clipPlane == glm::vec4(0.0f) && view.eye.y > kWaterLevel + kDeepWater)
        clipPlane = glm::vec4(0.0f, 1.0f, 0.0f, kDeepWater - kWaterLevel);
    const Frustum frustum(viewProjection, clipPlane);
    const bool ortho = view.projection[3][3] == 1.0f;
    const bool clip = clipPlane != glm::vec4(0.0f);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    if (clip)
        glEnable(GL_CLIP_DISTANCE0);

    const Shader& s = m_sceneShader;
    s.use();
    s.set("uView", view.view);
    s.set("uProjection", view.projection);
    s.set("uClipPlane", clipPlane);
    s.set("uEye", view.eye);
    s.set("uViewBack", glm::vec3(view.view[0][2], view.view[1][2], view.view[2][2]));
    s.set("uOrtho", ortho ? 1 : 0);
    s.set("uSunDirection", frame.sunDirection);
    s.set("uTime", frame.time);
    s.set("uMood", frame.mood());
    s.set("uStyle", static_cast<int>(frame.style));
    s.set("uComic", frame.comic);
    s.set("uPixelScale", frame.pixelScale() * view.resolution);
    LightBeam::setUniforms(s, frame);
    const bool mirrored = view.eye != frame.camera.eye;
    const bool mainView = !mirrored && view.clipPlane == glm::vec4(0.0f);
    s.set("uShading", mainView ? frame.budget.shading : frame.budget.shadingInWater);

    s.set("uUseShadow", shadows ? 1 : 0);
    s.set("uShadowMap", kShadowUnit);
    s.set("uLightMatrix", m_farShadow.matrix);
    s.set("uShadowTexelWorld", m_farShadow.texelWorld);
    m_farShadow.map.depth().bind(kShadowUnit);
    s.set("uNearShadowMap", kNearShadowUnit);
    s.set("uNearLightMatrix", m_nearShadow.matrix);
    s.set("uNearShadowTexelWorld", m_nearShadow.texelWorld);
    m_nearShadow.map.depth().bind(kNearShadowUnit);

    s.set("uUseCaustics", caustics ? 1 : 0);
    s.set("uCaustics", kCausticsUnit);
    const FocusArea lit = focusArea(frame.camera);
    s.set("uCausticsArea", glm::vec3(lit.center, lit.halfSize));
    if (caustics)
        caustics->bind(kCausticsUnit);

    s.set("uRockNormal", kRockUnit);
    s.set("uRockRelief", rockRelief ? 1.0f : 0.0f);
    m_rockNormal.bind(kRockUnit);
    s.set("uCaveRelief", kCaveUnit);
    s.set("uCaveTile", kCaveTile);
    s.set("uCaveDepth", kCaveDepth);
    s.set("uParallax", parallax ? 1 : 0);
    m_caveRelief.bind(kCaveUnit);

    const Headlight& light = m_headlight;
    s.set("uHeadlightMatrix", glm::perspective(2.0f * light.halfAngle, 1.0f, 0.1f, light.range)
                                  * glm::lookAt(light.position, light.position + light.direction, anyPerpendicularUp(light.direction)));
    s.set("uHeadlightShadowMatrix", m_headlightShadowMatrix);
    s.set("uHeadlightShadow", kHeadlightShadowUnit);
    m_headlightShadow.depth().bind(kHeadlightShadowUnit);
    s.set("uHeadlightPosition", light.position);
    s.set("uHeadlightColor", light.color * light.intensity);
    s.set("uHeadlightRange", light.range);
    s.set("uHeadlightCookie", kCookieUnit);
    m_headlightCookie.bind(kCookieUnit);
    s.set("uDissolveGlow", dissolveGlow);
    s.set("uPicture", kPictureUnit);
    m_noPicture.bind(kPictureUnit);

    for (const RenderItem& item : items) {
        if (!item.mesh || item.mesh->empty() || item.dissolve >= 1.0f || (item.instanced && item.mesh->instanceCount() == 0) || (mirrored && !item.reflected))
            continue;
        if (frustumCulling && !item.instanced) {
            const BoundingSphere sphere = transformSphere(item.model, item.mesh->boundsCenter(), item.mesh->boundsRadius());
            if (!frustum.intersectsSphere(sphere.center, sphere.radius)) {
                ++m_stats.culled;
                continue;
            }
        }
        s.set("uMaterial", static_cast<int>(item.material));
        s.set("uDissolve", item.dissolve);
        s.set("uRage", item.rage);
        s.set("uCreature", item.creature ? 1 : 0);
        s.set("uSway", item.sways ? 1 : 0);
        s.set("uCrown", item.crown);
        s.set("uAim", item.seeThrough && mainView ? frame.aim : glm::vec3(0.0f));
        if (item.wireframe) {
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            glEnable(GL_POLYGON_OFFSET_LINE);
            glPolygonOffset(-1.0f, -2.0f);
        }
        if (item.picture) { // it lies exactly on the skin of the car
            item.picture->bind(kPictureUnit);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(-0.5f, -4.0f * static_cast<float>(item.layer + 1));
        }
        drawItem(item);
        if (item.picture)
            glDisable(GL_POLYGON_OFFSET_FILL);
        if (item.wireframe) {
            glDisable(GL_POLYGON_OFFSET_LINE);
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        }
    }
    if (clip)
        glDisable(GL_CLIP_DISTANCE0);
}
