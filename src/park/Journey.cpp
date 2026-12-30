#include "park/Journey.h"

#include "core/ModelKit.h"
#include "park/Sights.h"
#include "park/Solid.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>

namespace park {

namespace {

using models::kit::place;
using MeshPtr = std::shared_ptr<const MeshData>;

constexpr float kTwoPi = 6.28318531f;
constexpr float kSeconds = 23.5f; // of a way at an even pace, without the slow end
constexpr float kSlowest = 27.0f, kFastest = 42.0f;
constexpr float kStopSpeed = 6.0f;
constexpr float kBanner = 3.5f;  // seconds; nothing happens before it has been read
constexpr float kResult = 2.3f;  // seconds, at least
constexpr float kLane = 5.6f;
constexpr float kRailHeight = 5.0f; // of what the cars collect
constexpr float kDropTime = 0.4f;
constexpr float kPitch = Train::kCarLength + Train::kCarGap;
// Jumping
constexpr float kHopLength = 0.82f; // seconds at the usual pace
constexpr float kHopHeight = 7.8f;
constexpr float kSeesWall = 80.0f;  // a jump that is wanted from here on comes at the right moment by itself
// Gulls
constexpr float kGullComes = 1.1f, kGullStays = 6.2f, kGullGoes = 1.4f; // seconds
constexpr int kGulls = 14;
// The shadow
constexpr float kDashSpeed = 60.0f;
constexpr int kRings = 7;

const glm::vec3 kIron(0.05f, 0.045f, 0.07f), kCream(0.95f, 0.86f, 0.66f), kGold(1.0f, 0.62f, 0.08f), kRed(0.86f, 0.06f, 0.05f), kNight(0.17f, 0.04f, 0.32f);

glm::vec3 colorOf(int i)
{
    constexpr std::array<glm::vec3, 5> kColors{{{1.0f, 0.18f, 0.12f}, {1.0f, 0.62f, 0.05f}, {0.05f, 0.75f, 0.65f}, {0.62f, 0.15f, 0.95f}, {1.0f, 0.15f, 0.5f}}};
    return kColors[static_cast<size_t>(i) % kColors.size()];
}

float wrapped(float s, float length) { return length > 0.0f ? s - length * std::floor(s / length) : 0.0f; }

MeshPtr keep(MeshData mesh) { return std::make_shared<const MeshData>(std::move(mesh)); }

const MeshPtr& bottleMesh()
{
    static const MeshPtr mesh = keep(models::lathe({{0.0f, -1.3f}, {0.95f, -1.3f}, {1.05f, -1.0f}, {1.05f, 0.35f}, {0.45f, 0.85f}, {0.42f, 1.35f}, {0.6f, 1.4f}, {0.6f, 1.65f}, {0.0f, 1.65f}}, 12,
                                                   glm::vec3(1.0f)));
    return mesh;
}

const MeshPtr& wallMesh() // barrels across all rails with a board in front
{
    static const MeshPtr mesh = [] {
        MeshData all;
        for (int i = -2; i <= 2; ++i)
            all.append(models::barrel(), glm::scale(place({3.4f * static_cast<float>(i), 0.6f, 0.0f}, {0.0f, 40.0f * static_cast<float>(i), 0.0f}), glm::vec3(1.15f)));
        for (int i = 0; i < 9; ++i)
            all.append(models::kit::bevelBox({0.98f, 0.75f, 0.25f}, 0.08f, i % 2 ? kCream : kRed), place({1.96f * static_cast<float>(i - 4), 2.7f, -1.9f}));
        for (const float x : {-7.5f, 7.5f})
            all.append(models::cylinder(0.35f, 0.35f, 4.2f, 8, kIron), place({x, -0.6f, -1.6f}));
        return keep(std::move(all));
    }();
    return mesh;
}

MeshData lantern() // of paper, open below
{
    MeshData all = models::kit::glowing(models::lathe({{1.5f, -2.0f}, {2.5f, -0.4f}, {2.6f, 0.8f}, {1.9f, 2.2f}, {0.0f, 2.7f}}, 14, glm::vec3(1.0f, 0.42f, 0.08f)), models::kit::Glow::Lamp);
    for (const float y : {-0.5f, 0.9f})
        all.append(models::lathe({{2.45f, -0.12f}, {2.75f, -0.12f}, {2.75f, 0.12f}, {2.45f, 0.12f}, {2.45f, -0.12f}}, 14, kRed), place({0.0f, y, 0.0f}));
    all.append(models::lathe({{1.4f, -2.2f}, {1.75f, -2.2f}, {1.75f, -1.9f}, {1.4f, -1.9f}, {1.4f, -2.2f}}, 14, kRed));
    all.append(models::kit::tube({{0.0f, -2.0f, 0.0f}, {0.25f, -3.4f, 0.0f}, {-0.1f, -4.8f, 0.1f}}, {0.12f, 0.22f, 0.05f}, 6, kRed));
    return all;
}

MeshData balloon()
{
    MeshData all = models::kit::ellipsoid({2.3f, 2.8f, 2.3f}, 16, glm::vec3(0.05f, 0.62f, 0.6f));
    all.append(models::kit::ellipsoid({0.5f, 0.8f, 0.3f}, 8, glm::vec3(0.9f)), place({0.95f, 1.2f, 1.75f}));
    all.append(models::lathe({{0.0f, -3.4f}, {0.6f, -3.4f}, {0.0f, -2.7f}}, 8, glm::vec3(0.05f, 0.62f, 0.6f)));
    all.append(models::kit::tube({{0.0f, -3.4f, 0.0f}, {0.5f, -5.4f, 0.2f}, {-0.2f, -7.6f, 0.0f}}, {0.07f, 0.07f, 0.07f}, 5, kCream));
    return all;
}

const MeshPtr& toyMesh(bool round, bool painted)
{
    static const std::array<MeshPtr, 4> meshes{keep(grey(lantern())), keep(lantern()), keep(grey(balloon())), keep(balloon())};
    return meshes[(round ? 2u : 0u) + (painted ? 1u : 0u)];
}

const MeshPtr& ringMesh() // faces +Z
{
    static const MeshPtr mesh = [] {
        constexpr int kSteps = 36;
        MeshData all;
        std::vector<glm::vec3> line;
        for (int i = 0; i <= kSteps; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / kSteps;
            line.push_back({9.4f * std::cos(a), 9.4f * std::sin(a), 0.0f});
        }
        all.append(models::kit::tube(line, std::vector<float>(line.size(), 0.85f), 8, glm::vec3(1.0f)));
        for (int i = 0; i < 9; ++i) { // drops that hang on it
            const float a = kTwoPi * static_cast<float>(i) / 9.0f;
            all.append(models::sphere(1.25f, 10, glm::vec3(1.0f)), place({9.4f * std::cos(a), 9.4f * std::sin(a), 0.0f}));
        }
        return keep(std::move(all));
    }();
    return mesh;
}

// A gull folded from paper; flies along +Z.
const MeshPtr& gullMesh()
{
    static const MeshPtr mesh = [] {
        const glm::vec3 paper(0.92f, 0.88f, 0.78f);
        MeshData all = models::kit::prism({{-0.75f, 0.35f}, {0.0f, -1.0f}, {0.75f, 0.35f}}, 4.4f, paper);
        MeshData head;
        models::kit::addPolygon(head, {{-0.75f, 0.35f, 0.0f}, {0.0f, -0.7f, 0.0f}, {0.0f, 0.5f, 2.3f}}, paper);
        models::kit::addPolygon(head, {{0.0f, -0.7f, 0.0f}, {0.75f, 0.35f, 0.0f}, {0.0f, 0.5f, 2.3f}}, 0.8f * paper);
        models::kit::addPolygon(head, {{0.75f, 0.35f, 0.0f}, {-0.75f, 0.35f, 0.0f}, {0.0f, 0.5f, 2.3f}}, paper);
        all.append(head, place({0.0f, 0.0f, 2.2f}));
        all.append(models::kit::prism({{-0.28f, 0.0f}, {0.0f, -0.4f}, {0.28f, 0.0f}}, 1.5f, glm::vec3(1.0f, 0.4f, 0.05f)), place({0.0f, 0.55f, 4.7f}));
        for (const float side : {-1.0f, 1.0f})
            all.append(models::sphere(0.2f, 8, kIron), place({0.36f * side, 0.42f, 3.1f}));
        return keep(std::move(all));
    }();
    return mesh;
}

const MeshPtr& wingMesh() // to +X from the origin
{
    static const MeshPtr mesh = [] {
        const glm::vec3 paper(1.0f, 0.3f, 0.05f); // so that they stand out from the paper around them
        MeshData all;
        models::kit::addPolygon(all, {{0.0f, 0.0f, -1.8f}, {0.0f, 0.0f, 1.9f}, {2.6f, 0.9f, 1.2f}, {2.6f, 0.9f, -1.5f}}, paper);
        models::kit::addPolygon(all, {{2.6f, 0.9f, -1.5f}, {2.6f, 0.9f, 1.2f}, {5.6f, 0.1f, -1.4f}}, 0.82f * paper);
        return keep(std::move(all));
    }();
    return mesh;
}

const MeshPtr& humpMesh() // a bow of the dragon's back out of the water
{
    static const MeshPtr mesh = [] {
        std::vector<glm::vec3> line;
        std::vector<float> radii;
        for (int i = 0; i <= 14; ++i) {
            const float a = 3.6f * (static_cast<float>(i) / 14.0f - 0.5f);
            line.push_back({0.0f, 5.4f * std::cos(a) + 0.6f, 5.6f * std::sin(a)});
            radii.push_back(2.7f - 0.35f * std::abs(a));
        }
        MeshData all = models::kit::tube(line, radii, 12, kNight);
        for (int i = -2; i <= 2; ++i) {
            const float a = 0.42f * static_cast<float>(i);
            const float size = 1.9f - 0.3f * static_cast<float>(std::abs(i));
            all.append(models::kit::prism({{-0.9f, 0.0f}, {0.9f, 0.0f}, {-0.5f, 2.2f}}, 0.4f, glm::vec3(0.45f, 0.06f, 0.75f)),
                       glm::scale(place({0.0f, 7.4f * std::cos(a) + 0.6f, 7.4f * std::sin(a)}, {0.0f, -90.0f, 0.0f}), glm::vec3(size)));
        }
        return keep(std::move(all));
    }();
    return mesh;
}

const MeshPtr& headMesh() // looks along +Z, the water at y = 0
{
    static const MeshPtr mesh = [] {
        MeshData all = models::kit::ellipsoid({4.0f, 3.2f, 5.6f}, 18, kNight);
        all.append(models::kit::ellipsoid({2.7f, 1.9f, 4.0f}, 14, kNight), place({0.0f, -0.6f, 5.4f}));
        for (const float side : {-1.0f, 1.0f}) {
            all.append(models::kit::tube({{1.9f * side, 2.2f, -1.0f}, {2.9f * side, 5.0f, -3.0f}, {2.4f * side, 7.6f, -6.0f}}, {0.95f, 0.6f, 0.05f}, 8, glm::vec3(0.45f, 0.06f, 0.75f)));
            all.append(models::kit::ellipsoid({0.6f, 0.5f, 0.6f}, 8, glm::vec3(0.45f, 0.06f, 0.75f)), place({1.1f * side, 0.9f, 8.6f}));
        }
        return keep(std::move(all));
    }();
    return mesh;
}

const MeshPtr& eyesMesh()
{
    static const MeshPtr mesh = [] {
        MeshData all;
        for (const float side : {-1.0f, 1.0f})
            all.append(models::kit::ellipsoid({0.6f, 0.95f, 1.2f}, 10, glm::vec3(1.0f)), place({3.0f * side, 1.4f, 3.1f}, {0.0f, 0.0f, 24.0f * side}));
        return keep(std::move(all));
    }();
    return mesh;
}

float hopAt(float way, float length)
{
    const float x = way / length;
    return x > 0.0f && x < 1.0f ? kHopHeight * 4.0f * x * (1.0f - x) : 0.0f;
}

void heart(const hud::Canvas& c, const ImVec2& p, float size, ImU32 color)
{
    ImVec2 points[24];
    for (int i = 0; i < 24; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / 24.0f, s = std::sin(a);
        points[i] = ImVec2(p.x + size * s * s * s, p.y - size * (0.8125f * std::cos(a) - 0.3125f * std::cos(2.0f * a) - 0.125f * std::cos(3.0f * a) - 0.0625f * std::cos(4.0f * a)));
    }
    c.list->AddConcavePolyFilled(points, 24, color);
    c.list->AddPolyline(points, 24, hud::kInk, 0.18f * size, ImDrawFlags_Closed);
}

// A small engine from the side, on the line at p.
void engine(const hud::Canvas& c, const ImVec2& p, float u, ImU32 color)
{
    const auto box = [&](float x0, float y0, float x1, float y1, ImU32 fill) { c.list->AddRectFilled(ImVec2(p.x + x0 * u, p.y + y0 * u), ImVec2(p.x + x1 * u, p.y + y1 * u), fill, 2.0f * u); };
    for (const bool inner : {false, true}) {
        const float e = inner ? 0.0f : 3.0f;
        const ImU32 fill = inner ? color : hud::kInk;
        box(-17.0f - e, -27.0f - e, -4.0f + e, -6.0f + e, fill); // cab
        box(-6.0f - e, -19.0f - e, 17.0f + e, -6.0f + e, fill);
        box(8.0f - e, -28.0f - e, 14.0f + e, -17.0f + e, fill);
    }
    for (const float x : {-11.0f, 1.0f, 12.0f}) {
        c.list->AddCircleFilled(ImVec2(p.x + x * u, p.y - 4.0f * u), 6.5f * u, hud::kInk, 16);
        c.list->AddCircleFilled(ImVec2(p.x + x * u, p.y - 4.0f * u), 3.0f * u, hud::kPaper, 12);
    }
}

} // namespace

Shot chaseShot(const World& world, const Terrain& terrain, float lean, bool fast)
{
    const Track& track = world.track;
    const float s = world.train.position();
    const float inside = terrain.inTunnel(s - 18.0f, 26.0f, 26.0f, 24.0f);
    const Frame behind = track.frameAt(s - glm::mix(46.0f, 34.0f, inside));
    const Frame ahead = track.frameAt(s + 26.0f);
    Shot shot;
    shot.eye = behind.position + glm::vec3(0.0f, glm::mix(19.0f, 8.5f, inside), 0.0f);
    shot.eye.y = std::max(shot.eye.y, inside > 0.5f ? shot.eye.y : terrain.height(shot.eye.x, shot.eye.z) + 5.0f);
    shot.target = ahead.position + glm::vec3(0.0f, 6.0f, 0.0f);
    shot.fov = fast ? 1.15f : 0.98f;
    shot.roll = -0.12f * lean;
    shot.follow = 7.0f;
    return shot;
}

const char* Journey::how(Kind kind)
{
    switch (kind) {
    case Kind::Bottles: return "[A] [D] lean into the bottles   [SPACE] jump over the barrels";
    case Kind::Lanterns: return "Move the mouse over everything grey: its colour gives ink";
    case Kind::Gulls: return "[MOUSE] click the gulls and they drop our ink";
    case Kind::Shadow: break;
    }
    return "[SHIFT] dash through every ring, or the shadow gets you";
}

float Journey::travelled(const World& world) const { return wrapped(world.train.position() - m_from, world.track.length()); }

glm::vec3 Journey::spot(const World& world, float at, float across, float height) const
{
    const Frame frame = world.track.frameAt(m_from + at);
    return frame.position + height * frame.up + across * glm::normalize(glm::cross(frame.tangent, frame.up));
}

glm::vec3 Journey::funnel(const World& world) const { return glm::vec3(world.train.carPose(world.track, 0).body * glm::vec4(models::kFunnelTop, 1.0f)); }

void Journey::begin(Scene& scene, const Route& route, float from, float to, Kind kind, Difficulty difficulty)
{
    end(scene.world);
    *this = Journey();
    m_state = State::Running;
    m_kind = kind;
    m_difficulty = difficulty;
    m_length = std::max(to - from, 1.0f);
    m_from = route.start + from;
    m_pace = glm::clamp(m_length / (kind == Kind::Shadow ? 1.16f * kSeconds : kSeconds), kSlowest, kFastest); // dashes make up for it
    if (kind == Kind::Bottles)
        scatterBottles(scene);
    else if (kind == Kind::Lanterns)
        scatterLanterns(scene);
    else if (kind == Kind::Shadow)
        scatterRings(scene);
    else
        m_unit = 1.0f / (difficulty == Difficulty::Easy ? 6.0f : difficulty == Difficulty::Normal ? 7.0f : 9.0f);
    m_nextGull = kBanner;
}

// Rows of bottles on one side after the other, and barrels that the train has to jump over.
void Journey::scatterBottles(Scene& scene)
{
    constexpr float kStep = 13.0f, kRow = 5.0f;
    const float first = kBanner * m_pace + 12.0f, last = m_length - 85.0f;
    float lane = scene.rng.uniform() < 0.5f ? -1.0f : 1.0f;
    int color = 0, part = 0, rows = 0;
    const auto add = [&](Item::Type type, float at, float across, float height) {
        Item item;
        item.type = type;
        item.place = at;
        item.across = across;
        item.height = height;
        item.color = color;
        m_items.push_back(item);
    };
    for (float s = first; s < last; ++part) {
        if (part % 3 == 2) {
            const float wall = s + 34.0f; // with some room before it
            if (wall + 20.0f > last)
                break;
            if (scene.terrain.inTunnel(m_from + wall, 25.0f, 25.0f, 5.0f) > 0.0f) {
                s += 30.0f;
                continue;
            }
            add(Item::Type::Wall, wall, 0.0f, 0.0f);
            add(Item::Type::Bottle, wall, 0.0f, kRailHeight + kHopHeight);
            s = wall + 36.0f;
            continue;
        }
        for (float k = 0.0f; k < kRow && s < last; k += 1.0f, s += kStep) {
            ++color;
            add(Item::Type::Bottle, s, lane * kLane, kRailHeight);
            if (rows > 0 && k == 2.0f)
                add(Item::Type::Barrel, s, -lane * kLane, kRailHeight);
        }
        s += 1.4f * kStep; // to change sides
        lane = -lane;
        ++rows;
    }
    int bottles = 0;
    for (const Item& item : m_items)
        bottles += item.type == Item::Type::Bottle;
    const float share = m_difficulty == Difficulty::Easy ? 0.42f : m_difficulty == Difficulty::Normal ? 0.52f : 0.64f;
    m_unit = 1.0f / std::max(share * static_cast<float>(bottles), 1.0f);
}

void Journey::scatterLanterns(Scene& scene)
{
    constexpr float kStep = 21.0f;
    float side = 1.0f;
    int count = 0;
    for (float s = kBanner * m_pace + 45.0f; s < m_length - 45.0f; s += kStep) {
        if (scene.terrain.inTunnel(m_from + s, 12.0f, 12.0f, 5.0f) > 0.0f)
            continue;
        Item item;
        item.type = count % 2 ? Item::Type::Balloon : Item::Type::Lantern;
        item.place = s;
        item.color = count;
        // Two on one side, two on the other.
        side = count % 4 < 2 ? 1.0f : -1.0f;
        item.across = side * scene.rng.range(11.0f, 21.0f);
        item.height = scene.rng.range(3.0f, 13.0f);
        item.at = spot(scene.world, s, item.across, item.height);
        item.at.y = std::max(item.at.y, scene.terrain.height(item.at.x, item.at.z) + 7.0f);
        m_items.push_back(item);
        ++count;
    }
    const float share = m_difficulty == Difficulty::Easy ? 0.42f : m_difficulty == Difficulty::Normal ? 0.52f : 0.66f;
    m_unit = 1.0f / std::max(share * static_cast<float>(count), 1.0f);
}

void Journey::scatterRings(Scene& scene)
{
    const float first = kBanner * m_pace + 50.0f, last = m_length - 155.0f;
    for (int i = 0; i < kRings; ++i) {
        Item item;
        item.type = Item::Type::Ring;
        item.place = glm::mix(first, last, static_cast<float>(i) / static_cast<float>(kRings - 1));
        for (int k = 0; k < 8 && scene.terrain.inTunnel(m_from + item.place, 10.0f, 10.0f, 5.0f) > 0.0f; ++k)
            item.place += 9.0f;
        item.color = i;
        if (item.place < m_length - 118.0f && (m_items.empty() || item.place > m_items.back().place + 45.0f))
            m_items.push_back(item);
    }
    const float needed = m_difficulty == Difficulty::Easy ? 0.5f : m_difficulty == Difficulty::Normal ? 0.6f : 0.75f;
    m_unit = 1.0f / std::max(std::ceil(needed * static_cast<float>(m_items.size())), 1.0f);
    m_danger = 0.2f;
}

void Journey::end(World& world)
{
    if (m_state == State::Off)
        return;
    world.train.loose.clear();
    world.train.lean = world.train.boost = 0.0f;
    m_state = State::Off;
}

void Journey::skip(Scene& scene)
{
    if (m_state != State::Running)
        return;
    World& world = scene.world;
    world.train.loose.clear();
    world.train.lean = 0.0f;
    world.train.place(world.track, m_from + m_length - 1.0f);
    m_skipped = true;
    m_state = State::Over;
    scene.fx.flash({1.0f, 0.93f, 0.75f}, 0.4f);
}

void Journey::addInk(Scene& scene, float amount, const glm::vec3& where, int color)
{
    m_drops.push_back({where, 0.0f, amount, color});
    scene.fx.shatter(where, 1.4f, 18, colorOf(color), 1.0f);
}

void Journey::spill(Scene& scene, float amount, const glm::vec3& where, const char* word)
{
    if (!full()) // what is full stays full
        m_ink = std::max(m_ink - amount, 0.0f);
    m_loss = 1.0f;
    scene.fx.miss();
    scene.fx.shake(0.45f);
    scene.fx.word(word, where, hud::kRed, 0.8f);
    scene.fx.shatter(where, 2.0f, 34, kNight, 1.2f);
    scene.fx.soundAt(Sound::Explosion, where, 0.55f);
}

void Journey::update(Scene& scene, const Input& input, float dt, float playerDt)
{
    if (m_state != State::Running && m_state != State::Result)
        return;
    World& world = scene.world;
    Train& train = world.train;
    m_age += playerDt;
    m_pointer = input.pointer;
    m_pulse = std::max(m_pulse - 3.0f * playerDt, 0.0f);
    m_loss = std::max(m_loss - 1.6f * playerDt, 0.0f);
    if (std::exchange(m_wantsSkip, false)) {
        skip(scene);
        return;
    }
    const float left = m_length - travelled(world);
    const float wish = m_dash > 0.0f ? kDashSpeed : m_pace;
    train.boost = 0.0f;
    train.cruiseSpeed = std::min(wish, std::max(1.1f * left, left > 1.0f ? kStopSpeed : 0.0f)); // there it waits for the result

    // Leaning is always possible.
    float lane = (input.right ? 1.0f : 0.0f) - (input.left ? 1.0f : 0.0f);
    m_lean += (0.42f * lane - m_lean) * std::min(9.0f * dt, 1.0f);
    train.lean = -m_lean; // the x axis of a car points to the left of its driver

    for (Item& item : m_items)
        item.since += dt;
    switch (m_kind) {
    case Kind::Bottles: updateBottles(scene, input, dt); break;
    case Kind::Lanterns: updateLanterns(scene, input); break;
    case Kind::Gulls: updateGulls(scene, input, dt); break;
    case Kind::Shadow: updateShadow(scene, input, dt); break;
    }

    const bool wasFull = full();
    for (Drop& drop : m_drops) {
        drop.age += dt;
        if (drop.age < kDropTime && left > 8.0f)
            continue;
        drop.age = 1e3f;
        m_pulse = 1.0f;
        if (full())
            scene.fx.score(50, funnel(world)); // there is still some use for it
        m_ink = std::min(m_ink + drop.amount, 1.0f);
        scene.fx.sound(Sound::Pickup, 0.5f);
    }
    m_drops.erase(std::remove_if(m_drops.begin(), m_drops.end(), [](const Drop& d) { return d.age > 1e2f; }), m_drops.end());
    if (full() && !wasFull) {
        const glm::vec3 p = funnel(world);
        scene.fx.word("TANK FULL!", p + glm::vec3(0.0f, 8.0f, 0.0f), hud::kRed, 1.1f);
        scene.fx.slowMotion(0.45f, 0.35f);
        scene.fx.sound(Sound::PowerUp);
        for (int i = 0; i < 5; ++i)
            scene.fx.shatter(p, 3.0f, 26, colorOf(i), 1.3f);
    }
    look(scene);
    m_shown += (m_ink - m_shown) * std::min(8.0f * playerDt, 1.0f);

    if (m_state == State::Running && left < 1.7f * m_pace) {
        m_state = State::Result;
        scene.fx.sound(full() ? Sound::Win : Sound::Whistle, 0.7f);
    }
    if (m_state != State::Result)
        return;
    m_resultAge += playerDt;
    if ((left < 1.5f || left > m_length + 1.0f) && m_resultAge > kResult) {
        world.train.loose.clear();
        m_state = State::Over;
    }
}

void Journey::hop(World& world) const
{
    Train& train = world.train;
    train.loose.clear();
    if (m_jump < 0.0f)
        return;
    std::vector<TrainCarPose> cars;
    for (int i = 0; i < train.carCount(); ++i) {
        TrainCarPose pose = train.carPose(world.track, i);
        const float h = hopAt(m_jump - kPitch * static_cast<float>(i), kHopLength * m_pace);
        const glm::mat4 up = glm::translate(glm::mat4(1.0f), {0.0f, h, 0.0f});
        pose.body = up * pose.body;
        pose.frontBogie = up * pose.frontBogie;
        pose.rearBogie = up * pose.rearBogie;
        pose.center.y += h;
        cars.push_back(pose);
    }
    train.loose = std::move(cars);
}

void Journey::updateBottles(Scene& scene, const Input& input, float dt)
{
    World& world = scene.world;
    const float gone = travelled(world), length = kHopLength * m_pace;
    float wall = 1e9f;
    for (const Item& item : m_items) {
        if (item.type == Item::Type::Wall && !item.gone && item.place > gone)
            wall = std::min(wall, item.place - gone);
    }
    if (m_jump >= 0.0f) {
        m_jump += world.train.speed() * dt;
        if (m_jump > length + kPitch * static_cast<float>(world.train.carCount() - 1))
            m_jump = -1.0f;
    }
    m_jumpWanted = m_jumpWanted || (input.action && m_jump < 0.0f);
    if (m_jumpWanted && m_jump < 0.0f && (wall > kSeesWall || wall < 0.5f * length)) {
        m_jumpWanted = false;
        m_jump = 0.0f;
        scene.fx.sound(Sound::FishLeap, 0.7f);
        const glm::vec3 p = world.train.carPose(world.track, 0).center;
        for (const float side : {-3.0f, 3.0f})
            scene.fx.puff(p + glm::vec3(side, -3.0f, 0.0f), {side, 1.5f, 0.0f}, 1.6f);
    }
    hop(world);

    // What the cars touch in the picture; a bottle that they only just miss counts as well.
    constexpr float kBottleReach = 2.5f, kBarrelReach = 1.2f;
    const std::vector<Solid> cars = trainSolids(world);
    for (Item& item : m_items) {
        if (item.gone || std::abs(item.place - gone) > 30.0f)
            continue;
        const glm::vec3 p = spot(world, item.place, item.across, item.height);
        if (item.type == Item::Type::Wall) {
            if (item.place - gone > 1.0f)
                continue;
            item.gone = true;
            item.since = 0.0f;
            if (hopAt(m_jump, length) > 2.0f) {
                ++m_jumped;
                item.since = 1e3f; // it stays
                scene.fx.word("HOP!", p + glm::vec3(0.0f, 14.0f, 0.0f), hud::kTeal, 0.75f);
            } else {
                spill(scene, 1.5f * m_unit, p + glm::vec3(0.0f, 4.0f, 0.0f), "CRASH!");
                scene.fx.explosion(p + glm::vec3(0.0f, 2.0f, 0.0f), 1.4f);
            }
            continue;
        }
        const bool barrel = item.type == Item::Type::Barrel;
        if (std::none_of(cars.begin(), cars.end(), [&](const Solid& car) { return touch(car, p, barrel ? kBarrelReach : kBottleReach); }))
            continue;
        item.gone = true;
        item.since = 0.0f;
        if (barrel) {
            spill(scene, m_unit, p, "OUCH!");
            continue;
        }
        ++m_done;
        addInk(scene, m_unit, p, item.color);
        scene.fx.score(10, p + glm::vec3(0.0f, 3.0f, 0.0f));
    }
}

void Journey::updateLanterns(Scene& scene, const Input& input)
{
    const float gone = travelled(scene.world);
    const float brush = m_difficulty == Difficulty::Easy ? 78.0f : m_difficulty == Difficulty::Normal ? 66.0f : 54.0f;
    for (Item& item : m_items) {
        if (item.gone || m_age < kBanner - 0.5f || item.place < gone - 40.0f || item.place > gone + 140.0f)
            continue;
        const glm::vec2 p = onCanvas(scene.view, item.at);
        const float size = 360.0f * scene.view.projection[1][1] * 2.6f / std::max(glm::distance(scene.view.eye, item.at), 5.0f); // its radius
        if (glm::distance(p, input.pointer) > brush + 0.7f * size)
            continue;
        item.gone = true;
        item.since = 0.0f;
        ++m_done;
        m_paint.push_back(item.at);
        addInk(scene, m_unit, item.at, item.color);
        scene.fx.shatter(item.at, 2.6f, 40, colorOf(item.color), 1.4f);
        scene.fx.score(10, item.at + glm::vec3(0.0f, 4.0f, 0.0f));
    }
}

glm::vec3 Journey::gullAt(const Scene& scene, const Gull& gull) const
{
    const float t = scene.time + gull.phase;
    const float in = glm::smoothstep(0.0f, kGullComes, gull.age), out = glm::smoothstep(0.0f, kGullGoes, gull.age - kGullComes - kGullStays);
    const float ahead = glm::mix(120.0f, 30.0f + 9.0f * std::sin(0.8f * t), in) + 40.0f * out;
    const float across = gull.side * (glm::mix(55.0f, 13.0f + 6.0f * std::sin(0.67f * t), in) + 45.0f * out);
    const float height = glm::mix(34.0f, gull.height + 2.6f * std::sin(1.3f * t), in) + 26.0f * out;
    glm::vec3 p = spot(scene.world, travelled(scene.world) + ahead, across, 0.0f);
    p.y += height;
    p.y = std::max(p.y, scene.terrain.height(p.x, p.z) + 6.0f);
    return p;
}

void Journey::updateGulls(Scene& scene, const Input& input, float dt)
{
    const float left = m_length - travelled(scene.world);
    scene.world.flock.scare(scene.world.train.carPose(scene.world.track, 0).center, 110.0f); // the real ones only confuse
    const bool open = scene.terrain.inTunnel(scene.world.train.position(), 50.0f, 40.0f, 10.0f) <= 0.0f;
    const float every = std::max((m_length - 180.0f) / m_pace - kBanner, 5.0f) / static_cast<float>(kGulls);
    if (m_age > m_nextGull && open && left > 130.0f && m_gullsCome < kGulls + 3) {
        m_nextGull = m_age + every;
        Gull gull;
        gull.side = m_gullsCome % 2 ? -1.0f : 1.0f;
        gull.phase = 2.3f * static_cast<float>(m_gullsCome);
        gull.height = scene.rng.range(8.0f, 15.0f);
        gull.at = gullAt(scene, gull);
        m_gulls.push_back(gull);
        ++m_gullsCome;
        scene.fx.soundAt(Sound::FishLeap, gull.at, 0.4f);
    }
    for (Gull& gull : m_gulls) {
        gull.age += dt;
        if (gull.shooed) {
            gull.since += dt;
            gull.at += dt * gull.way;
            gull.way.y += 14.0f * dt;
        } else {
            gull.at = gullAt(scene, gull);
            gull.away = gull.age > kGullComes + kGullStays;
        }
    }
    m_gulls.erase(std::remove_if(m_gulls.begin(), m_gulls.end(), [](const Gull& g) { return g.since > 1.6f || g.age > kGullComes + kGullStays + kGullGoes; }), m_gulls.end());
    if (!input.pressed)
        return;
    const float reach = m_difficulty == Difficulty::Easy ? 92.0f : m_difficulty == Difficulty::Normal ? 78.0f : 62.0f;
    Gull* nearest = nullptr;
    float best = reach;
    for (Gull& gull : m_gulls) {
        const float size = 360.0f * scene.view.projection[1][1] * 4.6f / std::max(glm::distance(scene.view.eye, gull.at), 5.0f);
        const float d = glm::distance(onCanvas(scene.view, gull.at), input.pointer) - 0.6f * size;
        if (!gull.shooed && d < best) {
            best = d;
            nearest = &gull;
        }
    }
    if (!nearest)
        return;
    nearest->shooed = true;
    const Frame frame = scene.world.track.frameAt(scene.world.train.position());
    nearest->way = m_pace * frame.tangent + 26.0f * nearest->side * glm::normalize(glm::cross(frame.tangent, frame.up)) + glm::vec3(0.0f, 17.0f, 0.0f);
    ++m_done;
    constexpr const char* kCries[] = {"SHOO!", "SQUAWK!", "DROP IT!"};
    scene.fx.word(kCries[m_done % 3], nearest->at + glm::vec3(0.0f, 4.0f, 0.0f), hud::kOrange, 0.6f);
    scene.fx.shatter(nearest->at, 2.0f, 22, {0.92f, 0.88f, 0.78f}, 1.2f); // feathers of paper
    scene.fx.hitStop(0.04f);
    addInk(scene, m_unit, nearest->at - glm::vec3(0.0f, 2.5f, 0.0f), m_done);
    scene.fx.score(20, nearest->at + glm::vec3(0.0f, 6.0f, 0.0f));
}

void Journey::updateShadow(Scene& scene, const Input& input, float dt)
{
    World& world = scene.world;
    const float gone = travelled(world);
    const float sees = m_difficulty == Difficulty::Easy ? 90.0f : m_difficulty == Difficulty::Normal ? 78.0f : 62.0f;
    float ring = 1e9f;
    for (const Item& item : m_items) {
        if (!item.gone && item.place > gone)
            ring = std::min(ring, item.place - gone);
    }
    m_bite += dt;
    m_rest = std::max(m_rest - dt, 0.0f);
    const bool wanted = input.dash && !m_dashHeld;
    m_dashHeld = input.dash;
    if (m_length - gone < 108.0f)
        m_dash = 0.0f; // time to brake
    else if (wanted && m_dash <= 0.0f && m_rest <= 0.0f && m_state == State::Running) {
        m_dash = 0.7f;
        scene.fx.sound(Sound::Whistle, 0.7f);
        scene.fx.shake(0.2f);
    }
    if (m_dash > 0.0f) {
        m_dash = ring < sees ? std::max(m_dash - dt, 0.35f) : m_dash - dt; // it lasts until the ring
        if (m_dash <= 0.0f)
            m_rest = 0.35f;
        scene.fx.speedLines(0.9f);
        const glm::vec3 p = world.train.carPose(world.track, world.train.carCount() - 1).center;
        scene.fx.foam({p.x, 0.5f, p.z}, 2.0f);
    }
    for (Item& item : m_items) {
        if (item.gone || item.place > gone)
            continue;
        item.gone = true;
        item.since = 0.0f;
        const glm::vec3 p = spot(world, item.place, 0.0f, kRailHeight);
        if (m_dash > 0.0f) {
            ++m_done;
            addInk(scene, m_unit, p, item.color);
            for (int k = 0; k < 9; ++k) {
                const float a = kTwoPi * static_cast<float>(k) / 9.0f;
                scene.fx.shatter(p + 9.0f * std::sin(a) * glm::vec3(0.0f, 1.0f, 0.0f) + 9.0f * std::cos(a) * glm::normalize(glm::cross(world.track.frameAt(m_from + item.place).tangent, {0.0f, 1.0f, 0.0f})), 1.0f, 10,
                                 colorOf(item.color + k), 1.2f);
            }
            scene.fx.word(m_done % 2 ? "WHOOSH!" : "ZOOM!", p + glm::vec3(0.0f, 13.0f, 0.0f), hud::kTeal, 0.8f);
            scene.fx.slowMotion(0.5f, 0.12f);
            scene.fx.score(30, p + glm::vec3(0.0f, 8.0f, 0.0f));
            m_danger = std::max(m_danger - 0.55f, 0.0f);
        } else {
            m_danger += 0.45f;
        }
        if (m_danger >= 1.0f && m_state == State::Running) {
            m_danger = 0.3f;
            m_bite = 0.0f;
            const glm::vec3 car = world.train.carPose(world.track, 1).center;
            spill(scene, 0.6f * m_unit, car + glm::vec3(0.0f, 6.0f, 0.0f), "CHOMP!");
            scene.fx.splash({car.x, 0.0f, car.z}, 4.0f);
            scene.fx.soundAt(Sound::BossRoar, car, 0.6f);
        }
    }
    if (m_state == State::Running)
        m_danger = std::min(m_danger + 0.05f * dt, 0.95f);
    else
        m_danger = std::max(m_danger - 0.5f * dt, -0.6f); // it gives up
}

std::vector<glm::vec3> Journey::colours(const World& world) const
{
    std::vector<glm::vec3> spots;
    const float gone = travelled(world);
    for (const Gull& gull : m_gulls)
        spots.emplace_back(gull.at.x, gull.at.z, 10.0f);
    for (const Item& item : m_items) {
        const bool toy = item.type == Item::Type::Lantern || item.type == Item::Type::Balloon;
        if (toy || item.gone || item.place < gone || item.place > gone + 170.0f)
            continue;
        const glm::vec3 p = spot(world, item.place, item.across, 0.0f);
        spots.emplace_back(p.x, p.z, item.type == Item::Type::Ring || item.type == Item::Type::Wall ? 16.0f : 9.0f);
    }
    return spots;
}

Shot Journey::shot(const World& world, const Terrain& terrain) const
{
    Shot shot = chaseShot(world, terrain, m_lean, m_dash > 0.0f);
    if (m_kind == Kind::Gulls || m_kind == Kind::Lanterns) {
        shot.target.y += 3.0f;
        shot.fov = 1.06f;
    } else if (m_kind == Kind::Shadow && terrain.inTunnel(world.train.position(), 40.0f, 60.0f, 20.0f) <= 0.0f) {
        shot.eye.y += 5.0f; // over the water beside the train
        shot.fov += 0.08f;
    }
    return shot;
}

void Journey::addProps(World& world, const Scene& scene) const
{
    if (m_state == State::Off || m_state == State::Over)
        return;
    const float gone = travelled(world), t = scene.time;
    for (const Item& item : m_items) {
        const bool taken = item.gone && item.since < 1e2f;
        if (item.place < gone - 60.0f || item.place > gone + 260.0f)
            continue;
        const Frame frame = world.track.frameAt(m_from + item.place);
        glm::mat4 m = frame.matrix();
        const glm::vec4 tint(colorOf(item.color), 1.0f);
        switch (item.type) {
        case Item::Type::Bottle:
        case Item::Type::Barrel:
            if (taken)
                break;
            m[3] = glm::vec4(spot(world, item.place, item.across, item.height), 1.0f);
            m = glm::rotate(m, 2.4f * t + item.place, glm::vec3(0.0f, 1.0f, 0.0f));
            if (item.type == Item::Type::Bottle) {
                world.props.push_back(meshProp(bottleMesh(), glm::scale(m, glm::vec3(1.3f)), tint));
            } else {
                Prop barrel;
                barrel.model = ModelId::Barrel;
                barrel.transform = glm::scale(m, glm::vec3(1.3f));
                barrel.tint = glm::vec4(0.35f, 0.3f, 0.4f, 1.0f);
                world.props.push_back(barrel);
            }
            break;
        case Item::Type::Wall:
            if (!taken)
                world.props.push_back(meshProp(wallMesh(), m));
            break;
        case Item::Type::Lantern:
        case Item::Type::Balloon: {
            const glm::vec3 p = item.at + glm::vec3(0.0f, 0.8f * std::sin(1.4f * t + item.place) + (taken ? 3.5f * item.since : 0.0f), 0.0f);
            const float pop = taken ? 1.0f + 0.7f * std::exp(-5.0f * item.since) * std::cos(16.0f * item.since) : 1.0f;
            m = glm::rotate(glm::translate(glm::mat4(1.0f), p), 0.6f * t + item.place, glm::vec3(0.0f, 1.0f, 0.0f));
            world.props.push_back(meshProp(toyMesh(item.type == Item::Type::Balloon, item.gone), glm::scale(m, glm::vec3(1.25f * pop))));
            break;
        }
        case Item::Type::Ring: {
            const bool next = !item.gone && item.place - gone < 95.0f;
            const float size = item.gone ? (m_done > 0 && item.since < 0.35f ? 1.0f + 1.5f * item.since : 0.0f) : next ? 1.0f + 0.05f * std::sin(14.0f * t) : 1.0f;
            if (size <= 0.0f)
                break;
            m[3] = glm::vec4(spot(world, item.place, 0.0f, kRailHeight), 1.0f);
            world.props.push_back(meshProp(ringMesh(), glm::scale(glm::rotate(m, 0.8f * t, glm::vec3(0.0f, 0.0f, 1.0f)), glm::vec3(size)), next ? glm::vec4(1.0f, 0.62f, 0.08f, 1.0f) : tint, next));
            break;
        }
        }
    }
    const glm::vec3 to = funnel(world);
    for (const Drop& drop : m_drops) {
        const float k = std::min(drop.age / kDropTime, 1.0f);
        const glm::vec3 p = glm::mix(drop.from, to, k * k) + glm::vec3(0.0f, 9.0f * k * (1.0f - k), 0.0f);
        const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), p), 14.0f * drop.age, glm::normalize(glm::vec3(1.0f, 0.4f, 0.2f)));
        world.props.push_back(meshProp(bottleMesh(), glm::scale(m, glm::vec3(1.2f - 0.5f * k)), glm::vec4(colorOf(drop.color), 1.0f)));
    }
    for (const Gull& gull : m_gulls) {
        const Frame frame = world.track.frameAt(world.train.position() + 25.0f);
        const glm::vec3 way = gull.shooed ? gull.way : gull.away ? glm::vec3(glm::mix(glm::vec3(frame.tangent), glm::vec3(0.0f, 1.0f, 0.0f), 0.4f)) : frame.tangent;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), gull.at) * glm::rotate(glm::mat4(1.0f), std::atan2(way.x, way.z) + (gull.shooed ? 7.0f * gull.since : 0.25f * std::sin(t + gull.phase)), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(1.55f));
        world.props.push_back(meshProp(gullMesh(), m));
        const float beat = 0.55f * std::sin((gull.shooed ? 26.0f : 9.0f) * t + gull.phase);
        for (const float side : {-1.0f, 1.0f}) {
            const glm::mat4 wing = glm::rotate(glm::translate(m, {0.55f * side, 0.3f, 0.2f}), side * beat, glm::vec3(0.0f, 0.0f, 1.0f));
            world.props.push_back(meshProp(wingMesh(), glm::scale(wing, glm::vec3(side, 1.0f, 1.0f))));
        }
        if (!gull.shooed)
            world.props.push_back(meshProp(bottleMesh(), glm::translate(m, {0.0f, -3.0f, 0.3f}), glm::vec4(colorOf(static_cast<int>(gull.phase)), 1.0f)));
    }
    if (m_kind != Kind::Shadow || m_danger < -0.5f)
        return;
    // Beside the train and a little behind it; the head comes closer with every ring that is missed.
    const float leap = m_bite < 0.9f ? std::sin(3.49f * m_bite) : 0.0f;
    const float head = gone + glm::mix(-2.0f, 28.0f, m_danger);
    for (int i = 0; i < 6; ++i) {
        const float at = head - 11.0f * static_cast<float>(i);
        glm::vec3 p = spot(world, at, glm::mix(23.0f, 14.0f, std::max(m_danger, 0.0f)) - 5.0f * leap + 2.2f * std::sin(1.7f * t - 0.9f * static_cast<float>(i)), 0.0f);
        if (scene.terrain.height(p.x, p.z) > -4.0f)
            continue; // it dives under the island
        const Frame frame = world.track.frameAt(m_from + at);
        const float turn = std::atan2(frame.tangent.x, frame.tangent.z);
        const float sea = scene.waterHeight ? scene.waterHeight({p.x, p.z}) : 0.0f;
        const float rises = 3.6f * std::sin(3.4f * t - 1.3f * static_cast<float>(i));
        p.y = i == 0 ? sea + 2.0f + 0.8f * std::sin(2.6f * t) + 8.0f * leap : sea - 3.0f + rises;
        const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), p), turn, glm::vec3(0.0f, 1.0f, 0.0f));
        if (i > 0) {
            world.props.push_back(meshProp(humpMesh(), glm::scale(m, glm::vec3(1.1f - 0.09f * static_cast<float>(i)))));
            continue;
        }
        const glm::mat4 looks = glm::scale(glm::rotate(m, -0.2f - 0.5f * leap, glm::vec3(1.0f, 0.0f, 0.0f)), glm::vec3(1.25f));
        world.props.push_back(meshProp(headMesh(), looks));
        world.props.push_back(meshProp(eyesMesh(), looks, glm::vec4(1.0f, 0.85f, 0.15f, 1.0f), true));
    }
}

void Journey::drawHud(const hud::Canvas& c, const Next& next, bool paused)
{
    using hud::Canvas;
    if (m_state == State::Off)
        return;
    const float u = c.u, middle = 0.5f * c.width;
    const float way = m_state == State::Over ? 1.0f : glm::clamp(m_way, 0.0f, 1.0f);

    // How far it is.
    const float x0 = middle - 200.0f * u, x1 = middle + 160.0f * u, y = 48.0f * u;
    c.list->AddLine(ImVec2(x0, y), ImVec2(x1, y), hud::kInk, 11.0f * u);
    c.list->AddLine(ImVec2(x0, y), ImVec2(x1, y), hud::kPaper, 5.0f * u);
    c.list->AddLine(ImVec2(x0, y), ImVec2(glm::mix(x0, x1, way), y), hud::kOrange, 5.0f * u);
    for (int i = 0; i <= 12; ++i) {
        const float x = glm::mix(x0, x1, static_cast<float>(i) / 12.0f);
        c.list->AddLine(ImVec2(x, y + 5.0f * u), ImVec2(x, y + 11.0f * u), hud::kInk, 4.0f * u);
    }
    c.text(x0 - 16.0f * u, y - 15.0f * u, 24.0f * u, hud::kPaper, "NEXT RIDE", Canvas::Align::Right);
    c.list->AddCircleFilled(ImVec2(x1 + 10.0f * u, y), 21.0f * u, hud::kInk, 32);
    c.list->AddCircleFilled(ImVec2(x1 + 10.0f * u, y), 17.0f * u, next.color, 32);
    c.text(x1 + 10.0f * u, y - 15.0f * u, 29.0f * u, hud::kPaper, "!", Canvas::Align::Center);
    c.text(x1 + 42.0f * u, y - 15.0f * u, 27.0f * u, next.color, next.name);
    engine(c, ImVec2(glm::mix(x0, x1 - 26.0f * u, way), y - 3.0f * u), u, hud::kRed);

    // The tank
    const float w = 520.0f * u, h = 40.0f * u, left = middle - 0.5f * w, top = c.height - 92.0f * u;
    const float beat = full() ? 0.5f + 0.5f * std::sin(8.0f * m_age) : 0.0f;
    const ImU32 color = m_loss > 0.0f && std::sin(40.0f * m_loss) > 0.0f ? hud::kRed : full() ? hud::kGold : hud::kTeal;
    c.text(left - 14.0f * u, top + 2.0f * u, 34.0f * u, hud::kPaper, "INK", Canvas::Align::Right);
    c.bar(left, top - 3.0f * m_pulse * u, w, h + 6.0f * m_pulse * u, m_shown, color, 2);
    heart(c, ImVec2(left + w + 38.0f * u, top + 0.5f * h), (25.0f + 5.0f * beat + 4.0f * m_pulse) * u, full() ? hud::kRed : IM_COL32(120, 96, 132, 255));
    c.text(left + w + 72.0f * u, top + 5.0f * u, 28.0f * u, full() ? hud::kGold : hud::kPaper, full() ? "+1 HEART!" : "= +1 HEART");
    if (m_state == State::Running && m_age > kBanner) {
        const char* line = how(m_kind);
        c.keyLine(middle - 0.5f * c.keyLineWidth(line, 21.0f * u), c.height - 25.0f * u, 21.0f * u, hud::kPaper, line, m_age);
    }

    if (m_state == State::Running && !paused) {
        const ImVec2 size(118.0f * u, 30.0f * u);
        c.text(c.width - 93.0f * u, c.height - 66.0f * u, 14.0f * u, hud::kPaper, "or hold ENTER", Canvas::Align::Center, 0.8f);
        if (hud::hudButton("SKIP", ImVec2(c.width - 34.0f * u - size.x, c.height - 46.0f * u), size, 18.0f * u, IM_COL32(150, 128, 160, 255)))
            m_wantsSkip = true;
        m_skipHeld = ImGui::IsKeyDown(ImGuiKey_Enter) && m_age > 1.0f ? m_skipHeld + ImGui::GetIO().DeltaTime : 0.0f;
        if (m_skipHeld > 0.0f)
            c.timeRing(ImVec2(c.width - 180.0f * u, c.height - 31.0f * u), 13.0f * u, std::min(m_skipHeld / 0.7f, 1.0f), hud::kGold);
        if (m_skipHeld > 0.7f)
            m_wantsSkip = true;
    }

    // What to do right now
    if (m_state == State::Running && m_age > kBanner - 0.4f) {
        const float jump = 1.0f + 0.06f * std::sin(10.0f * m_age);
        const auto call = [&](const char* line) { c.keyLine(middle - 0.5f * c.keyLineWidth(line, 46.0f * jump * u), 0.23f * c.height, 46.0f * jump * u, hud::kGold, line, m_age); };
        if (m_kind == Kind::Lanterns) { // the brush
            const ImVec2 p(m_pointer.x * u, m_pointer.y * u);
            const float r = (m_difficulty == Difficulty::Easy ? 78.0f : m_difficulty == Difficulty::Normal ? 66.0f : 54.0f) * u;
            c.list->AddCircle(p, r, hud::kInk, 48, 8.0f * u);
            c.list->AddCircle(p, r, hud::kGold, 48, 4.0f * u);
            c.list->AddCircleFilled(p, r - 4.0f * u, hud::withAlpha(hud::kGold, 0.16f), 48);
        }
        for (const ImVec2& p : m_marks) { // what the pointer should go to
            const float r = (34.0f + 5.0f * std::sin(9.0f * m_age)) * u;
            c.list->AddCircle(ImVec2(p.x * u, p.y * u), r, hud::kInk, 36, 7.0f * u);
            c.list->AddCircle(ImVec2(p.x * u, p.y * u), r, hud::kOrange, 36, 3.5f * u);
        }
        if (m_call == Call::Jump)
            call("[SPACE] JUMP!");
        else if (m_call == Call::Dash)
            call("[SHIFT] DASH NOW!");
        else if (m_call == Call::Click)
            call("[MOUSE] CLICK THE GULL!");
        else if (m_call == Call::Paint)
            call("MOUSE OVER THE GREY ONES!");
        else if (m_call == Call::Left)
            call("[A] LEAN LEFT!");
        else if (m_call == Call::Right)
            call("[D] LEAN RIGHT!");
    }

    const auto slide = [&](float age, float stays, float at, float height, ImU32 fill) { // x of its middle
        const float in = hud::easeOutBack(std::min(age / 0.3f, 1.0f)), out = std::max((age - stays) / 0.3f, 0.0f);
        const float x = (in - 1.0f + out * out) * c.width;
        c.slab(x - 60.0f * u, at - 7.0f * u, c.width + 120.0f * u, height + 14.0f * u, hud::kInk);
        c.slab(x - 60.0f * u, at, c.width + 120.0f * u, height, fill);
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 14; ++k)
                c.list->AddCircleFilled(ImVec2(x + (12.0f + 24.0f * static_cast<float>(k) + (row % 2 ? 12.0f : 0.0f)) * u, at + (20.0f + 38.0f * static_cast<float>(row)) * u), (9.0f - 0.6f * static_cast<float>(k)) * u,
                                        hud::withAlpha(hud::kInk, 0.28f), 14);
        return x + middle;
    };
    if (m_state == State::Running && m_age < kBanner + 0.3f) {
        constexpr const char* kTitles[] = {"THE INK ROAD", "SLEEPING LANTERNS", "THE GULLS STOLE OUR INK!", "THE SHADOW IS COMING!"};
        constexpr ImU32 kFills[] = {hud::kTeal, hud::kOrange, hud::kBlue, hud::kViolet};
        const float at = 0.17f * c.height;
        const float x = slide(m_age, kBanner, at, 158.0f * u, kFills[static_cast<size_t>(m_kind)]);
        c.text(x, at + 10.0f * u, 27.0f * u, hud::kPaper, kTitles[static_cast<size_t>(m_kind)], Canvas::Align::Center);
        c.text(x, at + 38.0f * u, 64.0f * u, hud::kGold, "FILL THE TANK: +1 HEART", Canvas::Align::Center);
        const char* line = how(m_kind);
        c.keyLine(x - 0.5f * c.keyLineWidth(line, 27.0f * u), at + 128.0f * u, 27.0f * u, hud::kPaper, line, m_age);
    } else if (m_state == State::Result) {
        const float at = 0.2f * c.height;
        const float x = slide(m_resultAge, 1e3f, at, 126.0f * u, full() ? hud::kRed : hud::kBlue);
        c.text(x, at + 8.0f * u, 66.0f * u, hud::kGold, full() ? "TANK FULL! +1 HEART" : m_ink >= 0.75f ? "ALMOST FULL!" : m_ink >= 0.4f ? "HALF FULL" : "ONLY A LITTLE INK", Canvas::Align::Center);
        c.text(x, at + 82.0f * u, 26.0f * u, hud::kPaper, full() ? "The next ride begins with one heart more." : "No extra heart this time. Next stop!", Canvas::Align::Center);
        if (full())
            for (const float side : {-1.0f, 1.0f})
                heart(c, ImVec2(x + side * 430.0f * u, at + 62.0f * u), (30.0f + 5.0f * beat) * u, hud::kPink);
    }
}

// What the pages show of the world; and the good player, who sees no more than that.
void Journey::look(const Scene& scene)
{
    const float gone = travelled(scene.world);
    m_way = gone / m_length;
    m_call = Call::None;
    m_marks.clear();
    if (m_state != State::Running)
        return;
    const float width = 720.0f * scene.view.projection[1][1] / scene.view.projection[0][0];
    const auto mark = [&](const glm::vec3& at) {
        const glm::vec2 p = onCanvas(scene.view, at);
        if (p.x > 0.0f && p.y > 0.0f && p.x < width && p.y < 720.0f)
            m_marks.push_back(ImVec2(p.x, p.y));
        return !m_marks.empty();
    };
    if (m_kind == Kind::Gulls) {
        for (const Gull& gull : m_gulls) {
            if (!gull.shooed && gull.age > 0.7f && !gull.away && mark(gull.at) && m_done < 2)
                m_call = Call::Click;
        }
        return;
    }
    for (const Item& item : m_items) {
        const float ahead = item.place - gone;
        if (item.gone || ahead < 0.0f)
            continue;
        if (item.type == Item::Type::Wall && ahead < kSeesWall && !m_jumpWanted && m_jump < 0.0f)
            m_call = Call::Jump;
        if (item.type == Item::Type::Ring && m_dash <= 0.0f && ahead < 70.0f)
            m_call = Call::Dash;
        if (item.type == Item::Type::Bottle && m_done < 2 && ahead < 60.0f && std::abs(item.across) > 1.0f && m_call == Call::None)
            m_call = item.across < 0.0f ? Call::Left : Call::Right;
        if ((item.type == Item::Type::Lantern || item.type == Item::Type::Balloon) && m_done < 4 && ahead < 140.0f && mark(item.at))
            m_call = Call::Paint;
    }
}

Input Journey::autoplay(const Scene& scene)
{
    Input input;
    input.pointer = m_autoPointer;
    if (m_state != State::Running)
        return input;
    const float gone = travelled(scene.world);
    std::optional<glm::vec3> goal;
    switch (m_kind) {
    case Kind::Bottles: {
        for (const Item& item : m_items) {
            const float ahead = item.place - gone;
            if (item.gone || ahead < -1.0f)
                continue;
            if (item.type == Item::Type::Wall && ahead < 45.0f && m_jump < 0.0f && !m_jumpWanted)
                input.action = true;
            if (item.type == Item::Type::Bottle && ahead < 17.0f && !input.left && !input.right) {
                input.left = item.across < -1.0f;
                input.right = item.across > 1.0f;
            }
        }
        break;
    }
    case Kind::Lanterns: {
        float nearest = 130.0f;
        for (const Item& item : m_items) {
            const float ahead = item.place - gone;
            if (!item.gone && ahead > -15.0f && ahead < nearest) {
                nearest = ahead;
                goal = item.at;
            }
        }
        break;
    }
    case Kind::Gulls:
        for (const Gull& gull : m_gulls) {
            if (!gull.shooed && gull.age > 0.8f && !gull.away && !goal)
                goal = gull.at;
        }
        break;
    case Kind::Shadow:
        for (const Item& item : m_items) {
            const float ahead = item.place - gone;
            if (!item.gone && ahead > 0.0f && ahead < 48.0f && m_dash <= 0.0f)
                input.dash = !m_dashHeld;
        }
        break;
    }
    if (goal) { // at the pace of a hand
        constexpr float kHand = 14.0f; // canvas units per step
        const glm::vec2 way = onCanvas(scene.view, *goal) - input.pointer;
        const float far = glm::length(way);
        if (far < 5e3f)
            input.pointer += way * std::min(kHand / std::max(far, 1e-3f), 1.0f);
        if (m_kind == Kind::Gulls && far < 30.0f && m_age > m_autoDelay) {
            input.pressed = true;
            m_autoDelay = m_age + 0.45f;
        }
        m_autoPointer = input.pointer;
    }
    return input;
}

} // namespace park
