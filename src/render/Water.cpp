#include "render/Water.h"

#include "core/Frustum.h"
#include "core/Ticker.h"
#include "gfx/Mesh.h"
#include "render/FocusArea.h"
#include "render/GlStateScope.h"
#include "render/HeightMapSequence.h"
#include "render/IndexGrid.h"
#include "render/LightBeam.h"
#include "render/WaterSim.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>

namespace {

constexpr int kCellsPerTile = 16; // divides both grids, see RenderBudget
constexpr float kCausticInterval = 1.0f / 31.0f; // seconds; the height maps change 30 times a second as well
constexpr float kCausticMargin = 4.0f; // light also comes in from this far outside the lit area
// Depth at which the light is caught. Deeper, the folded sheets blur into each other; shallower, they
// have not met yet. This is where the shallows around the islands show the sharpest web.
constexpr float kCausticFocus = 7.0f;
constexpr float kCausticDetail = 0.9f; // distance between samples of the height maps: finer waves only add noise
constexpr float kCausticSoftness = 0.09f; // the sun is no point: it draws lines of about this width
// Spacing of the surface grid: a * LINEAR + (1 - LINEAR) * a^POWER, for a from 0 at the origin to 1.
// Cells grow slowly near the origin, where the track is, and fast towards the horizon.
constexpr float kGridLinearPart = 0.34f;
constexpr float kGridPower = 6.0f;
constexpr float kHighestWave = 16.0f; // generous, for culling
// The outermost vertices lie this many eye heights away, less than half a pixel below the true horizon.
constexpr float kHorizonPerHeight = 3000.0f;
constexpr float kNearestHorizon = 20000.0f;
// A wavefront is drawn as a wall this much higher than the hump that the simulation starts with, and with a
// crest that is thrown forwards by this many widths; see water_wall.glsl.
constexpr float kWallHeight = 2.0f;
constexpr float kWallLean = 1.1f;
constexpr float kWallRise = 0.6f; // seconds
// Seconds after it breaks: until only the hump is left, and until the foam has gone.
constexpr float kWallFall = 1.3f;
constexpr float kWallFoamFade = 3.0f;
constexpr int kWaveCount = 6;
constexpr float kPi = 3.14159265f;
// The swell dies out where the grid gets too coarse to carry it.
constexpr float kSwellFadeStart = 200.0f;
constexpr float kSwellFadeEnd = 380.0f;

struct SineWave {
    float degrees; // direction of travel, from +x towards +z
    float length;
    float share; // of the total amplitude; the shares add up to 1
};
constexpr std::array<SineWave, kWaveCount> kWaves = {{
    {15.0f, 46.0f, 0.30f},
    {-20.0f, 31.0f, 0.24f},
    {42.0f, 22.0f, 0.18f},
    {-48.0f, 16.0f, 0.13f},
    {75.0f, 11.5f, 0.09f},
    {2.0f, 8.5f, 0.06f},
}};

struct WaveTerm {
    glm::vec2 k;
    float speed;
    float amplitude;
};

WaveTerm waveTerm(const SineWave& wave, const WaterSettings& settings)
{
    const float angle = wave.degrees * kPi / 180.0f;
    const float number = 2.0f * kPi / wave.length;
    // Deep-water dispersion: long waves run faster.
    return {number * glm::vec2(std::cos(angle), std::sin(angle)), std::sqrt(9.81f * number), settings.swell() * wave.share};
}

const std::array<std::string, kWaveCount>& waveUniformNames()
{
    static const std::array<std::string, kWaveCount> names = [] {
        std::array<std::string, kWaveCount> list;
        for (size_t i = 0; i < list.size(); ++i)
            list[i] = "uWaves[" + std::to_string(i) + "]";
        return list;
    }();
    return names;
}

// Along one axis, from the grid coordinate -1..1 to world units; the same formula as in water.vert.
float surfaceCoordinate(float u)
{
    const float a = std::abs(u);
    return std::copysign(kWaterHalfSize * (kGridLinearPart * a + (1.0f - kGridLinearPart) * std::pow(a, kGridPower)), u);
}

// A camera below the surface looks at the water from its other side.
bool isUnderwater(const WaterSettings& settings, const Whirlpool& whirlpool, const FrameContext& frame)
{
    const glm::vec3& eye = frame.camera.eye;
    const glm::vec2 place(eye.x, eye.z);
    return eye.y < kWaterLevel + sineWaveHeight(settings, place, frame.time) + whirlpool.height(place);
}

// The camera mirrored about the water plane. Mirroring the view alone would turn
// every triangle inside out, so the image is flipped vertically as well: two
// mirrorings make a proper rotation and front faces stay counter-clockwise.
// water.frag undoes the flip when it samples the image.
PassView mirrored(const PassView& camera)
{
    static_assert(kWaterLevel == 0.0f, "the mirror plane is y = 0");
    glm::mat4 flip(1.0f);
    flip[1][1] = -1.0f;
    PassView result;
    result.view = flip * camera.view * flip;
    result.projection = flip * camera.projection * flip;
    result.eye = glm::vec3(camera.eye.x, -camera.eye.y, camera.eye.z);
    return result;
}

void ensureSize(Framebuffer& target, int width, int height)
{
    if (target.id() == 0 || target.width() != width || target.height() != height)
        target = Framebuffer(width, height, {GL_R11F_G11F_B10F}, GL_DEPTH_COMPONENT24);
}

} // namespace

float sineWaveHeight(const WaterSettings& settings, const glm::vec2& xz, float time)
{
    float height = 0.0f;
    for (const SineWave& wave : kWaves) {
        const WaveTerm term = waveTerm(wave, settings);
        height += term.amplitude * std::sin(glm::dot(term.k, xz) - term.speed * time);
    }
    return height * (1.0f - glm::smoothstep(kSwellFadeStart, kSwellFadeEnd, glm::distance(xz, settings.center)));
}

// The formulas and constants of whirlpool.glsl.
float Whirlpool::height(const glm::vec2& xz) const
{
    const glm::vec2 p = (xz - center) / rim();
    const float t = glm::dot(p, p);
    if (strength <= 0.0f || t > 2.6f)
        return 0.0f;
    const float r = std::sqrt(t);
    const float fromRim = (r - 1.0f) / 0.17f;
    float sum = 0.9f * std::exp(-fromRim * fromRim);
    if (t < 1.0f) {
        const float edge = (1.0f - t) * (1.0f - t);
        const float phase = 3.0f * (std::atan2(p.y, p.x) + turn) + 7.5f * std::log(std::max(r, 0.03f));
        sum += 0.75f * 6.75f * t * edge * std::sin(phase) - 11.0f * edge * (0.45f + 0.55f / (1.0f + t / 0.09f));
    }
    return strength * sum;
}

struct Water::Impl {
    // The last wavefront.
    struct Wall {
        glm::vec2 crest{0.0f}; // a point on the crest of the hump in the simulation
        glm::vec2 direction{1.0f, 0.0f};
        float width = 0.0f; // 0 = there is none
        float height = 0.0f;
        float hump = 0.0f; // height that the damping has left in the simulation
        float age = 0.0f;
        float breaks = 0.0f; // at this age

        float risen() const { return glm::smoothstep(0.0f, kWallRise, age); }
        float stands() const { return risen() * (1.0f - glm::smoothstep(0.0f, kWallFall, age - breaks)); }
        float drawnHeight() const { return glm::mix(risen() * hump, height, stands()); }
    };

    WaterSim ripples;
    Ticker ticker; // for the ripples
    Wall wall;
    HeightMapSequence heightMap;
    std::optional<IndexGrid> surfaceGrid; // these four as fit() makes them
    std::optional<IndexGrid> causticGrid;
    Framebuffer rawCaustics;
    Framebuffer caustics;
    Framebuffer reflection;
    Framebuffer refraction;
    Shader surfaceShader{"water.vert", "water.frag"};
    Shader causticsShader{"caustics.vert", "caustics.frag"};
    Shader causticsBlurShader{"fullscreen.vert", "caustics_blur.frag"};
    const Texture* sky = nullptr;
    bool causticsLit = true; // false once the texture holds the neutral value
    float causticsTime = -1.0f; // of the last update
    FocusArea causticsArea;
    long long triangles = 0;
    int drawCalls = 0;

    void fit(const RenderBudget& budget); // sizes of grids and maps
    // Uniforms and textures of water_surface.glsl; units 0 and 1.
    void bindSurface(const Shader& shader, const WaterSettings& settings, float time) const;
    void setWall(const Shader& shader, bool shown) const; // uniforms of water_wall.glsl
    void renderCaustics(const WaterSettings& settings, const FrameContext& frame);
};

void Water::Impl::fit(const RenderBudget& budget)
{
    const auto make = [](std::optional<IndexGrid>& grid, int cells) {
        if (!grid || grid->tilesPerSide() != cells / kCellsPerTile)
            grid.emplace(cells, kCellsPerTile);
    };
    make(surfaceGrid, budget.surfaceCells);
    make(causticGrid, budget.causticCells);
    if (caustics.width() == budget.causticSize)
        return;
    const GlStateScope restore;
    rawCaustics = Framebuffer(budget.causticSize, budget.causticSize, {GL_R16F}, 0);
    caustics = Framebuffer(budget.causticSize, budget.causticSize, {GL_R16F}, 0);
    caustics.color().bind(0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
    causticsLit = true; // nothing is drawn yet: draw the light or the neutral value now
    causticsTime = -1.0f;
}

void Water::Impl::bindSurface(const Shader& shader, const WaterSettings& settings, float time) const
{
    for (size_t i = 0; i < kWaves.size(); ++i) {
        const WaveTerm term = waveTerm(kWaves[i], settings);
        shader.set(waveUniformNames()[i].c_str(), glm::vec4(term.k, term.speed, term.amplitude));
    }
    shader.set("uSwellFade", glm::vec2(kSwellFadeStart, kSwellFadeEnd));
    shader.set("uSeaCenter", settings.center);
    shader.set("uRippleCenter", ripples.center());
    shader.set("uTime", time);
    shader.set("uHeightMap", 0);
    shader.set("uHeightMapStrength", settings.chop());
    shader.set("uRipples", 1);
    shader.set("uRippleStrength", settings.waveEquation ? 1.0f : 0.0f);
    shader.set("uRippleHalfSize", kRippleHalfSize);
    heightMap.surface().bind(0);
    ripples.surface().bind(1);
}

void Water::Impl::setWall(const Shader& shader, bool shown) const
{
    const float stands = shown ? wall.stands() : 0.0f;
    const float foam = shown ? wall.risen() * (1.0f - glm::smoothstep(0.0f, kWallFoamFade, wall.age - wall.breaks)) : 0.0f;
    shader.set("uWallCrest", wall.crest);
    shader.set("uWallDirection", wall.direction);
    shader.set("uWallSize", glm::vec2(shown ? wall.width : 0.0f, WaterSim::kCrestHalfLength));
    shader.set("uWallHeight", glm::vec2(wall.drawnHeight(), wall.hump));
    shader.set("uWallLean", kWallLean * stands);
    shader.set("uWallShare", glm::vec2(stands, foam));
}

void Water::Impl::renderCaustics(const WaterSettings& settings, const FrameContext& frame)
{
    if (!settings.caustics && !causticsLit)
        return;
    const float age = frame.time - causticsTime;
    const FocusArea area = focusArea(frame.camera);
    if (settings.throttleCaustics && !frame.complete && settings.caustics && causticsLit && area == causticsArea && causticsTime >= 0.0f && age >= 0.0f && age < kCausticInterval)
        return;
    causticsTime = frame.time;
    causticsArea = area;
    const GlStateScope restore;
    if (!settings.caustics) {
        caustics.bind();
        const float neutral[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        glClearBufferfv(GL_COLOR, 0, neutral);
    } else {
        rawCaustics.bind();
        const float dark[4] = {};
        glClearBufferfv(GL_COLOR, 0, dark);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_CLIP_DISTANCE0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE); // folded light sheets add up
        // Near the horizon the light would come in from outside the simulated area.
        glm::vec3 sun = frame.sunDirection;
        sun.y = std::max(sun.y, 0.1f);

        causticsShader.use();
        bindSurface(causticsShader, settings, frame.time);
        const int cells = frame.budget.causticCells;
        causticsShader.set("uGridCells", cells);
        causticsShader.set("uCenter", area.center);
        causticsShader.set("uHalfSize", area.halfSize);
        causticsShader.set("uMargin", kCausticMargin);
        causticsShader.set("uFocus", kCausticFocus);
        causticsShader.set("uDetail", kCausticDetail);
        causticsShader.set("uRefractiveIndex", std::max(settings.refractiveIndex, 1.0f));
        causticsShader.set("uSunDir", glm::normalize(sun));
        const float size = static_cast<float>(caustics.width());
        const float texel = 2.0f * area.halfSize / size;
        causticsShader.set("uTexelArea", texel * texel);
        causticGrid->draw();
        triangles += 2 * cells * cells;
        ++drawCalls;

        glDisable(GL_BLEND);
        caustics.bind();
        causticsBlurShader.use();
        causticsBlurShader.set("uLight", 0);
        causticsBlurShader.set("uStep", std::max(kCausticSoftness / texel, 0.5f) / size);
        rawCaustics.color().bind(0);
        drawFullscreenTriangle();
    }
    causticsLit = settings.caustics;
    caustics.color().bind(0);
    glGenerateMipmap(GL_TEXTURE_2D);
}

Water::Water() : m_impl(std::make_unique<Impl>()) {}
Water::~Water() = default;

void Water::setSky(const Texture& cubemap)
{
    m_impl->sky = &cubemap;
}

void Water::addDrop(const glm::vec2& xz, float radius, float strength)
{
    m_impl->ripples.addDrop(xz, radius, strength);
}

void Water::addWavefront(const glm::vec2& point, const glm::vec2& direction, float width, float strength, float reach)
{
    if (glm::dot(direction, direction) < 1e-12f)
        return;
    const glm::vec2 forward = glm::normalize(direction);
    // The crest that one sees is ahead of the hump by the lean.
    const glm::vec2 hump = point - kWallLean * width * forward;
    m_impl->ripples.addWavefront(hump, forward, width, strength);
    if (strength > 0.0f)
        m_impl->wall = {hump, forward, width, kWallHeight * strength, strength, 0.0f, reach / WaterSim::kWaveSpeed};
}

float Water::bigWaveHeight(const glm::vec2& xz) const
{
    const Impl::Wall& wall = m_impl->wall;
    if (wall.width == 0.0f || !settings.waveEquation)
        return 0.0f;
    const glm::vec2 from = xz - wall.crest;
    const float stands = wall.stands();
    // The crest has been thrown forwards: before it the water drops at once, and behind it slowly.
    const float ahead = glm::dot(from, wall.direction) / wall.width - kWallLean * stands;
    const float across = ahead * glm::mix(1.0f, ahead > 0.0f ? 4.0f : 0.55f, stands);
    const float along = glm::dot(from, glm::vec2(-wall.direction.y, wall.direction.x)) / WaterSim::kCrestHalfLength;
    return wall.drawnHeight() * std::exp(-across * across - along * along * along * along);
}

Water::Crest Water::bigWave(const glm::vec2& xz) const
{
    const Impl::Wall& wall = m_impl->wall;
    if (wall.width == 0.0f || !settings.waveEquation)
        return {};
    const glm::vec2 side(-wall.direction.y, wall.direction.x);
    const float along = glm::clamp(glm::dot(xz - wall.crest, side), -WaterSim::kCrestHalfLength, WaterSim::kCrestHalfLength);
    return {wall.crest + along * side, wall.stands()};
}

glm::vec2 Water::moveTo(const glm::vec2& xz)
{
    settings.center = WaterSim::kStride * glm::round(xz / WaterSim::kStride);
    m_impl->ripples.moveTo(settings.center);
    return settings.center;
}

void Water::calm()
{
    m_impl->ripples.calm();
    m_impl->wall = Impl::Wall();
    whirlpool = Whirlpool();
}

void Water::update(float dt)
{
    Impl::Wall& wall = m_impl->wall;
    if (m_impl->ticker.step(dt)) { // their equation needs steps of one length
        m_impl->ripples.step(Ticker::kTick, settings.rippleDamping);
        if (!exact)
            m_impl->ripples.forgetOldSteps();
        // The damping acts on the speed, in which a wave has half its energy.
        wall.hump *= std::sqrt(glm::clamp(settings.rippleDamping, 0.0f, 1.0f));
    }
    if (wall.width == 0.0f)
        return;
    wall.age += dt;
    wall.crest += WaterSim::kWaveSpeed * dt * wall.direction;
    if (wall.hump < 0.1f && wall.age > wall.breaks + kWallFoamFade)
        wall = Impl::Wall();
}

void Water::catchUp()
{
    m_impl->ripples.catchUp();
}

void Water::forgetOldRipples()
{
    m_impl->ripples.forgetOldSteps();
}

void Water::prepare(const FrameContext& frame, const DrawSceneFn& drawScene)
{
    Impl& impl = *m_impl;
    impl.triangles = impl.drawCalls = 0;
    impl.fit(frame.budget);
    impl.ripples.updateSurface(impl.ticker.part());
    impl.heightMap.update(frame.time);
    impl.renderCaustics(settings, frame);
    if (frame.width <= 0 || frame.height <= 0)
        return;

    const GlStateScope restore;
    const bool underwater = isUnderwater(settings, whirlpool, frame);
    const float side = underwater ? -1.0f : 1.0f;
    // Keep a strip beyond the flat plane: wave troughs and crests uncover it.
    const float swell = 0.6f * std::abs(settings.swell());
    const auto pass = [&](Framebuffer& target, int width, int height, PassView view, float keepSide, float margin) {
        ensureSize(target, width, height);
        target.bind();
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        const float black[4] = {};
        const float farthest = 1.0f;
        glClearBufferfv(GL_COLOR, 0, black);
        glClearBufferfv(GL_DEPTH, 0, &farthest);
        view.resolution = static_cast<float>(height) / static_cast<float>(frame.height);
        view.clipPlane = glm::vec4(0.0f, keepSide, 0.0f, margin - keepSide * kWaterLevel);
        // Half of the view below the water is sky above the horizon, which the waves never show.
        view.wholeSky = keepSide > 0.0f || frame.budget.refractionDivisor == 1;
        drawScene(view);
    };
    const int divisor = settings.halfReflection ? 2 : 1;
    const int below = frame.budget.refractionDivisor;
    if (settings.sceneReflection)
        pass(impl.reflection, std::max(frame.width / divisor, 1), std::max(frame.height / divisor, 1), mirrored(frame.camera), side,
             0.2f);
    if (settings.sceneRefraction)
        pass(impl.refraction, std::max(frame.width / below, 1), std::max(frame.height / below, 1), frame.camera, -side, 1.0f + swell);
}

void Water::draw(const FrameContext& frame)
{
    Impl& impl = *m_impl;
    if (!impl.sky)
        throw std::logic_error("Water::setSky must be called before draw");

    const GlStateScope restore;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL); // the horizon is beyond the far plane, where the depth ends at 1
    glEnable(GL_DEPTH_CLAMP);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE); // seen from below as well
    glDisable(GL_BLEND);
    glDisable(GL_CLIP_DISTANCE0);

    const PassView& camera = frame.camera;
    const Shader& shader = impl.surfaceShader;
    shader.use();
    impl.bindSurface(shader, settings, frame.time);
    shader.set("uGridCells", impl.surfaceGrid->tilesPerSide() * kCellsPerTile);
    shader.set("uHalfSize", kWaterHalfSize);
    shader.set("uLinearPart", kGridLinearPart);
    shader.set("uPower", kGridPower);
    const float horizon = std::max(kHorizonPerHeight * std::abs(camera.eye.y - kWaterLevel), kNearestHorizon) / kWaterHalfSize;
    shader.set("uHorizon", horizon);
    // Size of a pixel in the world: the same everywhere in the top view, otherwise it grows with the distance.
    const float pixel = 2.0f / (camera.projection[1][1] * static_cast<float>(frame.height));
    shader.set("uPixelSize", camera.projection[3][3] == 1.0f ? glm::vec2(pixel, 0.0f) : glm::vec2(0.0f, pixel));
    const glm::mat4 viewProjection = camera.projection * camera.view;
    shader.set("uViewProjection", viewProjection);
    shader.set("uInvViewProjection", glm::inverse(viewProjection));
    shader.set("uFloorY", kSeaFloorY);
    shader.set("uSwellHeight", settings.swell());
    shader.set("uEye", camera.eye);
    shader.set("uForward", -glm::vec3(camera.view[0][2], camera.view[1][2], camera.view[2][2]));
    shader.set("uViewport", glm::vec2(static_cast<float>(frame.width), static_cast<float>(frame.height)));
    shader.set("uSunDir", glm::normalize(frame.sunDirection));
    shader.set("uMood", frame.mood());
    shader.set("uRain", frame.rain);
    shader.set("uBolt", frame.bolt);
    shader.set("uStyle", static_cast<int>(frame.style));
    shader.set("uComic", frame.comic);
    shader.set("uPixelScale", frame.pixelScale());
    LightBeam::setUniforms(shader, frame);
    static constexpr std::array<const char*, 4> kWakeNames{{"uWakes[0]", "uWakes[1]", "uWakes[2]", "uWakes[3]"}};
    const size_t wakes = std::min(frame.wakes.size(), kWakeNames.size());
    shader.set("uWakeCount", static_cast<int>(wakes));
    for (size_t i = 0; i < wakes; ++i)
        shader.set(kWakeNames[i], frame.wakes[i]);
    shader.set("uRefractiveIndex", std::max(settings.refractiveIndex, 1.0f));
    // The images exist only after prepare() has run with the setting on.
    const bool reflection = settings.sceneReflection && impl.reflection.id() != 0;
    const bool refraction = settings.sceneRefraction && impl.refraction.id() != 0;
    shader.set("uSceneReflection", reflection ? 1 : 0);
    shader.set("uSceneRefraction", refraction ? 1 : 0);
    shader.set("uUnderwater", isUnderwater(settings, whirlpool, frame) ? 1 : 0);
    impl.setWall(shader, settings.waveEquation);
    shader.set("uWhirlpool", glm::vec4(whirlpool.center, whirlpool.rim(), whirlpool.strength));
    shader.set("uWhirlpoolTurn", whirlpool.turn);
    shader.set("uWhirlpoolGlow", whirlpool.glow);
    shader.set("uSky", 2);
    shader.set("uReflection", 3);
    shader.set("uRefraction", 4);
    shader.set("uRefractionDepth", 5);
    impl.sky->bind(2);
    if (reflection)
        impl.reflection.color().bind(3);
    if (refraction) {
        impl.refraction.color().bind(4);
        impl.refraction.depth().bind(5);
    }

    const Frustum frustum(viewProjection);
    const int tiles = impl.surfaceGrid->tilesPerSide();
    const auto edge = [tiles](int i) { return surfaceCoordinate(2.0f * static_cast<float>(i) / static_cast<float>(tiles) - 1.0f); };
    // The wall leaves its tile, and a whirlpool draws the vertices together.
    const float lean = std::max(kWallLean * impl.wall.width, whirlpool.strength > 0.0f ? 0.4f * whirlpool.rim() : 0.0f);
    const int drawn = impl.surfaceGrid->draw([&](int column, int row) {
        if (!settings.tileCulling)
            return true;
        glm::vec3 lo(edge(column) - lean, -kHighestWave, edge(row) - lean);
        glm::vec3 hi(edge(column + 1) + lean, kHighestWave, edge(row + 1) + lean);
        if (column == 0 || row == 0 || column == tiles - 1 || row == tiles - 1) { // reaches out to the horizon
            const glm::vec3 reach(horizon, 1.0f, horizon);
            lo = glm::min(lo, reach * lo);
            hi = glm::max(hi, reach * hi);
        }
        const glm::vec3 middle(settings.center.x, 0.0f, settings.center.y);
        lo += middle;
        hi += middle;
        return frustum.intersectsBox(lo, hi);
    });
    glDisable(GL_DEPTH_CLAMP);
    impl.triangles += 2LL * drawn * kCellsPerTile * kCellsPerTile;
    ++impl.drawCalls;
}

long long Water::triangles() const
{
    return m_impl->triangles;
}

int Water::drawCalls() const
{
    return m_impl->drawCalls;
}

const Texture& Water::causticsTexture() const
{
    return m_impl->caustics.color();
}

const Texture& Water::rippleTexture() const
{
    return m_impl->ripples.state();
}
