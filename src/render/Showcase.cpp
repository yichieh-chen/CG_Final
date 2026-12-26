#include "render/Showcase.h"

#include "core/Models.h"
#include "render/ParticleSystem.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

constexpr float kStandTop = 1.8f;
constexpr float kSpacing = 20.0f;
// The game models float; this puts their lowest point on the stand.
constexpr float kScale[] = {1.0f, 0.42f, 4.0f, 2.2f};
constexpr float kLift[] = {3.7f, 4.2f, 8.0f, 2.0f};
constexpr float kTop[] = {12.5f, 17.0f, 7.0f, 11.0f}; // above the lifted origin
constexpr float kMiddle[] = {7.5f, 10.2f, 8.0f, 7.5f}; // above the stand
const glm::vec3 kChipColor[] = {{0.27f, 0.08f, 0.55f}, {0.45f, 0.08f, 0.30f}, {0.95f, 0.16f, 0.09f}, {1.0f, 0.82f, 0.35f}};
const char* const kBonusName[] = {"Repair kit", "Spread shot", "Double score"};

// The same speed as in the game, then a pause and the way back.
constexpr float kBreakTime = 1.2f;
constexpr float kGoneTime = 1.0f;
constexpr float kReturnTime = 0.8f;

} // namespace

const glm::vec3 Showcase::kCenter(8.0f, 0.0f, 142.0f);

const Showcase::CreatureMesh& Showcase::load(int level)
{
    const auto make = [](CreatureMesh& mesh, MeshData data) -> const CreatureMesh& {
        mesh.surface = Mesh(data);
        for (Vertex& v : data.vertices)
            v.color = glm::vec3(1.0f);
        mesh.edges = Mesh(data);
        return mesh;
    };
    if (isFish()) {
        if (m_fish.surface.empty()) {
            make(m_fish, models::flyingFish());
            make(m_fishWing, models::flyingFishWing());
        }
        return m_fish;
    }
    if (isBonus()) {
        CreatureMesh& mesh = m_bonuses[static_cast<size_t>(level)];
        return mesh.surface.empty() ? make(mesh, level == 0 ? models::repairKit() : level == 1 ? models::spreadShot() : models::doubleScore()) : mesh;
    }
    CreatureMesh& mesh = m_creatures[static_cast<size_t>(settings.creature)][static_cast<size_t>(level)];
    return mesh.surface.empty() ? make(mesh, settings.creature == 0 ? models::seaMonster(level) : models::bossHead(level)) : mesh;
}

int Showcase::standCount() const
{
    if (isBonus())
        return static_cast<int>(m_bonuses.size());
    return settings.compareLevels && !isFish() ? kLevels : 1; // the body of a fish is not subdivided
}

std::vector<Showcase::Exhibit> Showcase::exhibits(int level) const
{
    const int count = standCount();
    if (count == 1)
        return {{kCenter, level}};
    std::vector<Exhibit> row;
    for (int i = 0; i < count; ++i)
        row.push_back({kCenter + glm::vec3(kSpacing * (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)), 0.0f, 0.0f), i});
    return row;
}

float Showcase::halfWidth() const
{
    return 0.5f * kSpacing * static_cast<float>(standCount() - 1) + 9.0f;
}

void Showcase::update(float dt, ParticleSystem& particles)
{
    m_time += dt;
    const bool tick = m_ticker.step(dt);
    if (m_shatterTime < 0.0f)
        return;
    m_shatterTime += dt;
    const float back = (m_shatterTime - kBreakTime - kGoneTime) / kReturnTime;
    if (back >= 1.0f) {
        m_shatterTime = -1.0f;
        settings.dissolve = 0.0f;
        return;
    }
    settings.dissolve = back > 0.0f ? 1.0f - back : std::min(m_shatterTime / kBreakTime, 1.0f);
    if (!settings.visible || m_shatterTime > 0.85f * kBreakTime || !tick)
        return;
    const std::vector<Exhibit> row = exhibits(0);
    const int chips = std::max(9 / static_cast<int>(row.size()), 4);
    for (const Exhibit& exhibit : row)
        particles.shatter(exhibit.stand + glm::vec3(0.0f, kStandTop + kMiddle[settings.creature], 0.0f), 5.0f, chips, kChipColor[settings.creature]);
}

void Showcase::add(RenderList& items, const CreatureMesh& mesh, const glm::mat4& model) const
{
    RenderItem item;
    item.mesh = &mesh.surface;
    item.model = model;
    item.dissolve = settings.dissolve;
    items.push_back(item);
    if (settings.wireframe) {
        item.mesh = &mesh.edges;
        item.material = Material::Emissive;
        item.tint = glm::vec4(1.0f, 0.92f, 0.62f, 1.0f);
        item.wireframe = true;
        item.castShadow = false;
        items.push_back(item);
    }
}

// It hangs in the air as at the top of a leap, and beats its wings more slowly than in the game.
void Showcase::addFish(RenderList& items, const glm::mat4& stand)
{
    const CreatureMesh& fish = load(0);
    const float beat = std::sin(9.0f * m_time);
    glm::mat4 body = glm::translate(stand, glm::vec3(0.0f, 0.5f * std::sin(1.4f * m_time) - 0.25f * beat, 0.0f));
    body = glm::rotate(body, 0.8f + 0.5f * std::sin(0.5f * m_time), glm::vec3(0.0f, 1.0f, 0.0f));
    body = glm::rotate(body, -0.2f - 0.1f * std::sin(1.4f * m_time), glm::vec3(1.0f, 0.0f, 0.0f));
    body = glm::scale(body, glm::vec3(kScale[2]));
    add(items, fish, body);
    for (const float side : {-1.0f, 1.0f})
        add(items, m_fishWing, body * models::fishWingPose(side, 0.45f + 0.5f * beat, 0.0f));
}

void Showcase::append(RenderList& items, int level)
{
    if (!settings.visible)
        return;
    if (m_stand.empty())
        m_stand = Mesh(models::lathe({{8.6f, kSeaFloorY - 1.0f}, {7.0f, 0.4f}, {7.6f, 0.6f}, {7.6f, kStandTop - 0.3f}, {7.2f, kStandTop}},
                                     24, {0.52f, 0.47f, 0.42f}));
    const size_t creature = static_cast<size_t>(settings.creature);
    for (const Exhibit& exhibit : exhibits(level)) {
        RenderItem item;
        item.mesh = &m_stand;
        item.model = glm::translate(glm::mat4(1.0f), exhibit.stand);
        item.material = Material::Rock;
        items.push_back(item);

        glm::mat4 lifted = glm::translate(item.model, glm::vec3(0.0f, kStandTop + kLift[creature], 0.0f));
        if (isBonus())
            lifted = glm::rotate(lifted, 0.7f * std::sin(0.8f * m_time), glm::vec3(0.0f, 1.0f, 0.0f));
        if (isFish())
            addFish(items, lifted);
        else
            add(items, load(exhibit.level), glm::scale(lifted, glm::vec3(kScale[creature])));
    }
}

std::vector<Showcase::Tag> Showcase::tags(int level) const
{
    std::vector<Tag> list;
    if (!settings.visible)
        return list;
    const size_t creature = static_cast<size_t>(settings.creature);
    for (const Exhibit& exhibit : exhibits(level)) {
        const size_t index = static_cast<size_t>(exhibit.level);
        const int triangles = isFish()    ? m_fish.surface.triangleCount() + 2 * m_fishWing.surface.triangleCount()
                              : isBonus() ? m_bonuses[index].surface.triangleCount()
                                          : m_creatures[creature][index].surface.triangleCount();
        const std::string name = isFish() ? "Flying fish" : isBonus() ? kBonusName[index] : "Level " + std::to_string(exhibit.level);
        list.push_back({exhibit.stand + glm::vec3(0.0f, kStandTop + kLift[creature] + kTop[creature] + 2.0f, 0.0f),
                        name + "\n" + std::to_string(triangles) + " triangles"});
    }
    return list;
}
