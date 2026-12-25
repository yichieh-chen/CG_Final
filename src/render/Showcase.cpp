#include "render/Showcase.h"

#include "core/Models.h"
#include "render/ParticleSystem.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>

namespace {

constexpr float kStandTop = 1.8f;
constexpr float kSpacing = 20.0f;
// The game models float; this puts their lowest point on the stand.
constexpr float kScale[] = {1.0f, 0.42f};
constexpr float kLift[] = {3.7f, 4.2f};
constexpr float kTop[] = {12.5f, 17.0f}; // above the lifted origin
const glm::vec3 kChipColor[] = {{0.27f, 0.08f, 0.55f}, {0.45f, 0.08f, 0.30f}};

// The same speed as in the game, then a pause and the way back.
constexpr float kBreakTime = 1.2f;
constexpr float kGoneTime = 1.0f;
constexpr float kReturnTime = 0.8f;

} // namespace

const glm::vec3 Showcase::kCenter(8.0f, 0.0f, 142.0f);

void Showcase::load(int creature, int level)
{
    CreatureMesh& mesh = m_creatures[static_cast<size_t>(creature)][static_cast<size_t>(level)];
    if (!mesh.surface.empty())
        return;
    MeshData data = creature == 0 ? models::seaMonster(level) : models::bossHead(level);
    mesh.surface = Mesh(data);
    for (Vertex& v : data.vertices)
        v.color = glm::vec3(1.0f);
    mesh.edges = Mesh(data);
}

std::vector<Showcase::Exhibit> Showcase::exhibits(int level) const
{
    if (!settings.compareLevels)
        return {{kCenter, level}};
    std::vector<Exhibit> row;
    for (int i = 0; i < kLevels; ++i)
        row.push_back({kCenter + glm::vec3(kSpacing * (static_cast<float>(i) - 0.5f * static_cast<float>(kLevels - 1)), 0.0f, 0.0f), i});
    return row;
}

float Showcase::halfWidth() const
{
    return (settings.compareLevels ? 0.5f * kSpacing * static_cast<float>(kLevels - 1) : 0.0f) + 9.0f;
}

void Showcase::update(float dt, ParticleSystem& particles)
{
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
    if (!settings.visible || m_shatterTime > 0.85f * kBreakTime)
        return;
    const std::vector<Exhibit> row = exhibits(0);
    const int chips = std::max(9 / static_cast<int>(row.size()), 4);
    for (const Exhibit& exhibit : row)
        particles.shatter(exhibit.stand + glm::vec3(0.0f, kStandTop + 0.6f * kTop[settings.creature], 0.0f), 5.0f, chips, kChipColor[settings.creature]);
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
        load(settings.creature, exhibit.level);
        const CreatureMesh& mesh = m_creatures[creature][static_cast<size_t>(exhibit.level)];
        RenderItem item;
        item.mesh = &m_stand;
        item.model = glm::translate(glm::mat4(1.0f), exhibit.stand);
        item.material = Material::Rock;
        items.push_back(item);

        item.mesh = &mesh.surface;
        item.model = glm::scale(glm::translate(item.model, glm::vec3(0.0f, kStandTop + kLift[creature], 0.0f)), glm::vec3(kScale[creature]));
        item.material = Material::Plain;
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
}

std::vector<Showcase::Tag> Showcase::tags(int level) const
{
    std::vector<Tag> list;
    if (!settings.visible)
        return list;
    const size_t creature = static_cast<size_t>(settings.creature);
    for (const Exhibit& exhibit : exhibits(level)) {
        const int triangles = m_creatures[creature][static_cast<size_t>(exhibit.level)].surface.triangleCount();
        list.push_back({exhibit.stand + glm::vec3(0.0f, kStandTop + kLift[creature] + kTop[creature] + 2.0f, 0.0f),
                        "Level " + std::to_string(exhibit.level) + "\n" + std::to_string(triangles) + " triangles"});
    }
    return list;
}
