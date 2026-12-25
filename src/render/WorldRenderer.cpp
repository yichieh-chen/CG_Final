#include "render/WorldRenderer.h"

#include "core/Sweep.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <random>

namespace {

constexpr float kTunnelRadius = 8.0f;
constexpr float kTunnelReach = 6.0f; // how far a tunnel sticks out of the hill
constexpr float kPointRadius = 2.0f;

float randomIn(std::minstd_rand& rng, float lo, float hi)
{
    return std::uniform_real_distribution<float>(lo, hi)(rng);
}

struct Range {
    float begin = 0.0f;
    float length = 0.0f;
};

// Arc-length ranges where the track is buried in an island.
std::vector<Range> buriedRanges(const Track& track, const models::Island& island, const glm::vec3& origin)
{
    constexpr float kStep = 2.0f;
    const int count = std::max(8, static_cast<int>(track.length() / kStep));
    const float step = track.length() / static_cast<float>(count);
    std::vector<char> buried(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const glm::vec3 p = track.frameAt(step * static_cast<float>(i)).position - origin;
        buried[static_cast<size_t>(i)] = island.height(p.x, p.z) > p.y - 1.0f;
    }
    const auto clear = std::find(buried.begin(), buried.end(), 0);
    if (clear == buried.end())
        return {{0.0f, track.length() - 0.1f}};

    std::vector<Range> ranges;
    const int first = static_cast<int>(clear - buried.begin()); // start in the open so that no range is cut in two
    for (int k = 0; k < count; ++k) {
        if (!buried[static_cast<size_t>((first + k) % count)])
            continue;
        const int start = k;
        while (k < count && buried[static_cast<size_t>((first + k) % count)])
            ++k;
        const float length = static_cast<float>(k - start) * step + 2.0f * kTunnelReach;
        if (length > 4.0f * kTunnelReach) // a shallow scrape needs no tunnel
            ranges.push_back({static_cast<float>(first + start) * step - kTunnelReach, std::min(length, track.length() - 0.1f)});
    }
    return ranges;
}

// True when the part of the track that differs between before and after comes near a site.
bool changedNear(const IslandSite& site, const Track& before, const Track& after)
{
    const std::vector<ControlPoint>& old = before.points();
    const std::vector<ControlPoint>& now = after.points();
    const size_t n = now.size();
    if (old.size() != n || before.curveType() != after.curveType())
        return true;
    const float reach = site.params.radius + kTunnelRadius + kTunnelReach;
    const auto passes = [&](const Track& track, size_t segment) {
        constexpr int kSteps = 16;
        for (int i = 0; i <= kSteps; ++i) {
            const float u = static_cast<float>(segment) + static_cast<float>(i) / static_cast<float>(kSteps);
            const glm::vec3 d = track.frameAtParam(u).position - site.position;
            if (d.x * d.x + d.z * d.z < reach * reach && d.y < 1.3f * site.params.height + 2.0f)
                return true;
        }
        return false;
    };
    // An interpolating curve moves everywhere, though less and less with the distance from the edit.
    const auto moved = [&](size_t segment) {
        for (int i = 0; i < 4; ++i) {
            const float u = static_cast<float>(segment) + 0.25f * static_cast<float>(i);
            const Frame a = before.frameAtParam(u);
            const Frame b = after.frameAtParam(u);
            if (glm::distance(a.position, b.position) > 1e-3f || glm::distance(a.up, b.up) > 1e-3f)
                return true;
        }
        return false;
    };
    for (size_t segment = 0; segment < n; ++segment) {
        bool changed = after.curveType() == CurveType::Interpolating && moved(segment);
        for (size_t k = 0; k < 4; ++k) { // a segment depends on the points from one before to two after
            const size_t i = (segment + n - 1 + k) % n;
            changed = changed || old[i].position != now[i].position || old[i].up != now[i].up;
        }
        if (changed && (passes(before, segment) || passes(after, segment)))
            return true;
    }
    return false;
}

// Removes terrain triangles that would block the inside of a tunnel.
MeshData cutTunnel(const MeshData& terrain, const glm::vec3& origin, const std::vector<Frame>& path)
{
    glm::vec3 lo(1e9f);
    glm::vec3 hi(-1e9f);
    for (const Frame& f : path) {
        lo = glm::min(lo, f.position - origin - 2.0f * kTunnelRadius);
        hi = glm::max(hi, f.position - origin + 2.0f * kTunnelRadius);
    }
    const auto inside = [&](const glm::vec3& p) {
        if (glm::any(glm::lessThan(p, lo)) || glm::any(glm::greaterThan(p, hi)))
            return false;
        for (const Frame& f : path) {
            const glm::vec3 d = p + origin - f.position;
            if (std::abs(glm::dot(d, f.tangent)) > 1.2f)
                continue;
            const float side = glm::dot(d, f.right);
            const float up = glm::dot(d, f.up);
            const float arch = up - 0.35f * kTunnelRadius;
            if (up > -1.0f && std::abs(side) < kTunnelRadius + 0.4f &&
                (arch < 0.0f || side * side + arch * arch < (kTunnelRadius + 0.4f) * (kTunnelRadius + 0.4f)))
                return true;
        }
        return false;
    };
    MeshData result;
    result.vertices = terrain.vertices;
    for (size_t i = 0; i + 2 < terrain.indices.size(); i += 3) {
        const glm::vec3& a = terrain.vertices[terrain.indices[i]].position;
        const glm::vec3& b = terrain.vertices[terrain.indices[i + 1]].position;
        const glm::vec3& c = terrain.vertices[terrain.indices[i + 2]].position;
        if (inside((a + b + c) / 3.0f) || inside(0.5f * (a + b)) || inside(0.5f * (b + c)) || inside(0.5f * (c + a)))
            continue;
        result.indices.insert(result.indices.end(), {terrain.indices[i], terrain.indices[i + 1], terrain.indices[i + 2]});
    }
    return result;
}

} // namespace

float controlPointRadius(const WorldViewSettings& settings, int index, const glm::vec3& position)
{
    const float radius = std::max(kPointRadius, settings.minPointSize * glm::distance(settings.eye, position));
    return index == settings.selectedPoint ? 1.3f * radius : radius;
}

WorldRenderer::WorldRenderer(const World& world)
    : m_seaFloor(models::seaFloor(kWaterHalfSize, kSeaFloorY, 5)),
      m_controlPoint(models::sphere(kPointRadius, 16, glm::vec3(1.0f))),
      m_controlUp(models::cylinder(0.35f, 0.35f, 5.0f, 8, glm::vec3(1.0f))),
      m_locomotive(models::locomotive()),
      m_caboose(models::caboose()),
      m_bogie(models::bogie())
{
    m_passengerCars[0] = Mesh(models::passengerCar({0.80f, 0.62f, 0.36f}));
    m_passengerCars[1] = Mesh(models::passengerCar({0.62f, 0.09f, 0.12f}));
    for (size_t i = 0; i < m_riders.size(); ++i)
        m_riders[i] = Mesh(models::rider(static_cast<float>(i) / static_cast<float>(m_riders.size() - 1)));

    const auto model = [this](ModelId id) -> Mesh& { return m_models[static_cast<size_t>(id)]; };
    model(ModelId::Treasure) = Mesh(models::treasure());
    model(ModelId::Buoy) = Mesh(models::buoy());
    model(ModelId::Bullet) = Mesh(models::bullet());
    model(ModelId::TurretBase) = Mesh(models::turretBase());
    model(ModelId::TurretBarrel) = Mesh(models::turretBarrel());
    model(ModelId::GunBarrels) = Mesh(models::gunBarrels());
    model(ModelId::Marker) = Mesh(models::sphere(1.0f, 20, glm::vec3(1.0f)));

    buildSites(world);
}

void WorldRenderer::buildSites(const World& world)
{
    constexpr int kPalmKinds = 4;
    constexpr int kRockKinds = 3;
    m_palms.resize(kPalmKinds);
    m_rocks.resize(kRockKinds);
    for (int i = 0; i < kPalmKinds; ++i) {
        models::PalmParams params;
        params.height = 9.0f + 2.2f * static_cast<float>(i);
        params.lean = 0.12f + 0.09f * static_cast<float>(i);
        params.fronds = 7 + i % 3;
        params.seed = static_cast<unsigned>(i + 1);
        PalmGroup& group = m_palms[static_cast<size_t>(i)];
        group.nearby.mesh = Mesh(models::palm(params));
        params.coarse = true;
        group.distant.mesh = Mesh(models::palm(params));
    }
    for (int i = 0; i < kRockKinds; ++i) {
        models::RockParams params;
        params.size = 2.4f + 0.9f * static_cast<float>(i);
        params.seed = static_cast<unsigned>(i + 1);
        InstanceGroup& group = m_rocks[static_cast<size_t>(i)];
        group.mesh = Mesh(models::rock(params));
        group.material = Material::Rock;
    }

    m_lamp = Mesh(models::sphere(1.3f, 14, glm::vec3(1.0f)));
    for (const IslandSite& site : world.sites) {
        m_islands.push_back(models::island(site.params));
        const models::Island& island = m_islands.back();
        m_islandMeshes.emplace_back(island.mesh);

        std::minstd_rand rng(site.params.seed * 7919u + 1u);
        const float reach = site.params.radius;
        const auto scatter = [&](int count, bool palms, int kinds, float lowest, float highest, float maxSlope, float sink) {
            for (int placed = 0, tries = 0; placed < count && tries < count * 60; ++tries) {
                const float x = randomIn(rng, -reach, reach);
                const float z = randomIn(rng, -reach, reach);
                const float y = island.height(x, z);
                const glm::vec2 slope(island.height(x + 1.0f, z) - y, island.height(x, z + 1.0f) - y);
                const bool crowded = site.lighthouseHeight > 0.0f && x * x + z * z < 90.0f;
                if (y < lowest || y > highest || glm::length(slope) > maxSlope || crowded)
                    continue;
                // Keep the scenery off the starting track.
                const glm::vec3 p = site.position + glm::vec3(x, y, z);
                bool nearTrack = false;
                for (float s = 0.0f; s < world.track.length() && !nearTrack; s += 4.0f) {
                    const glm::vec3 d = world.track.frameAt(s).position - p;
                    nearTrack = glm::dot(glm::vec2(d.x, d.z), glm::vec2(d.x, d.z)) < 100.0f && d.y > -4.0f && d.y < 18.0f;
                }
                if (nearTrack)
                    continue;
                glm::mat4 m = glm::translate(glm::mat4(1.0f), p - glm::vec3(0.0f, sink, 0.0f));
                m = glm::rotate(m, randomIn(rng, 0.0f, 6.2831853f), glm::vec3(0.0f, 1.0f, 0.0f));
                m = glm::scale(m, glm::vec3(randomIn(rng, 0.8f, 1.25f)));
                const float shade = randomIn(rng, 0.85f, 1.1f);
                const size_t kind = static_cast<size_t>(rng() % static_cast<unsigned>(kinds));
                (palms ? m_palms[kind].all : m_rocks[kind].instances).push_back({m, glm::vec4(shade, shade, shade, 1.0f)});
                ++placed;
            }
        };
        scatter(site.palms, true, kPalmKinds, 1.5f, 0.6f * site.params.height, 0.6f, 0.3f);
        scatter(site.rocks, false, kRockKinds, -4.0f, 2.0f, 2.0f, 0.4f);

        if (site.lighthouseHeight > 0.0f) {
            models::LighthouseParams params;
            params.height = site.lighthouseHeight;
            params.radius = 0.13f * site.lighthouseHeight;
            m_lighthouses.emplace_back(models::lighthouse(params));
            const glm::vec3 base = site.position + glm::vec3(0.0f, island.height(0.0f, 0.0f) - 0.8f, 0.0f);
            m_lighthouseTransforms.push_back(glm::translate(glm::mat4(1.0f), base));
            m_lampPositions.push_back(base + models::lighthouseLamp(params));
        }
    }
    m_tunnels.resize(world.sites.size());
    for (InstanceGroup& group : m_rocks)
        group.mesh.setInstances(group.instances);
}

void WorldRenderer::rebuildTrack(const World& world, bool adaptive)
{
    TrackMeshOptions options;
    options.adaptive = adaptive;
    options.supportBaseY = kSeaFloorY;
    options.gapBegin = world.gapBegin;
    options.gapEnd = world.gapEnd;
    const TrackMesh mesh = buildTrackMesh(world.track, options);
    m_railFrames = mesh.railFrames;
    m_rails = Mesh(mesh.rails);
    m_supports = Mesh(mesh.supports);
    m_ties.mesh = Mesh(mesh.tie);
    m_ties.instances.clear();
    for (const glm::mat4& tie : mesh.tieInstances)
        m_ties.instances.push_back({tie, glm::vec4(1.0f)});
    m_ties.mesh.setInstances(m_ties.instances);

    for (size_t i = 0; i < m_islands.size(); ++i) {
        if (m_trackRevision == 0 || changedNear(world.sites[i], m_tunnelTrack, world.track))
            rebuildTunnels(world, i);
    }
    m_tunnelTrack = world.track;

    m_trackRevision = world.track.revision();
    m_gapBegin = world.gapBegin;
    m_gapEnd = world.gapEnd;
    m_adaptive = adaptive;
}

// The tunnels of one island, and its terrain with the holes for them.
void WorldRenderer::rebuildTunnels(const World& world, size_t site)
{
    const glm::vec3 origin = world.sites[site].position;
    std::vector<Mesh>& tunnels = m_tunnels[site];
    tunnels.clear();
    std::vector<Frame> tunnelPath;
    for (const Range& range : buriedRanges(world.track, m_islands[site], origin)) {
        tunnels.emplace_back(buildTunnel(world.track, range.begin, range.begin + range.length, kTunnelRadius));
        std::vector<Frame> floorPath;
        for (float s = 0.0f; s <= range.length; s += 1.0f)
            floorPath.push_back(world.track.frameAt(range.begin + s));
        tunnelPath.insert(tunnelPath.end(), floorPath.begin(), floorPath.end());
        const std::vector<glm::vec2> slab = {{-kTunnelRadius, -2.0f}, {kTunnelRadius, -2.0f}, {kTunnelRadius, -1.15f}, {-kTunnelRadius, -1.15f}};
        tunnels.emplace_back(sweep(slab, floorPath, false, {0.26f, 0.22f, 0.24f}));
    }
    m_islandMeshes[site] = Mesh(tunnelPath.empty() ? m_islands[site].mesh : cutTunnel(m_islands[site].mesh, origin, tunnelPath));
}

void WorldRenderer::loadCreatures(int detail)
{
    m_models[static_cast<size_t>(ModelId::SeaMonster)] = Mesh(models::seaMonster(detail));
    m_models[static_cast<size_t>(ModelId::BossHead)] = Mesh(models::bossHead(detail));
    m_creatureDetail = detail;
}

void WorldRenderer::updateDetail(const glm::vec3& eye, bool enabled)
{
    constexpr float kFar = 130.0f;
    constexpr float kMargin = 8.0f; // so that a tree near the limit does not flicker between the levels
    for (PalmGroup& group : m_palms) {
        const bool first = group.isDistant.empty();
        group.isDistant.resize(group.all.size(), 0);
        bool changed = first;
        for (size_t i = 0; i < group.all.size(); ++i) {
            const float limit = group.isDistant[i] ? kFar - kMargin : kFar + kMargin;
            const char distant = enabled && glm::distance(glm::vec3(group.all[i].model[3]), eye) > limit;
            changed = changed || distant != group.isDistant[i];
            group.isDistant[i] = distant;
        }
        if (!changed) // leaving the buffers alone also keeps the cached shadows valid
            continue;
        group.nearby.instances.clear();
        group.distant.instances.clear();
        for (size_t i = 0; i < group.all.size(); ++i)
            (group.isDistant[i] ? group.distant : group.nearby).instances.push_back(group.all[i]);
        group.nearby.mesh.setInstances(group.nearby.instances);
        group.distant.mesh.setInstances(group.distant.instances);
    }
}

void WorldRenderer::addGroup(const InstanceGroup& group, bool instancing)
{
    RenderItem item;
    item.mesh = &group.mesh;
    item.material = group.material;
    if (instancing) {
        item.instanced = true;
        m_list.push_back(item);
        return;
    }
    for (const Instance& instance : group.instances) {
        item.model = instance.model;
        item.tint = instance.color;
        m_list.push_back(item);
    }
}

const RenderList& WorldRenderer::build(const World& world, const WorldViewSettings& settings)
{
    if (world.track.revision() != m_trackRevision || settings.adaptiveRails != m_adaptive ||
        world.gapBegin != m_gapBegin || world.gapEnd != m_gapEnd)
        rebuildTrack(world, settings.adaptiveRails);
    if (settings.creatureDetail != m_creatureDetail)
        loadCreatures(settings.creatureDetail);

    m_list.clear();
    const auto add = [this](const Mesh& mesh, const glm::mat4& model, Material material, const glm::vec4& tint = glm::vec4(1.0f)) -> RenderItem& {
        RenderItem item;
        item.mesh = &mesh;
        item.model = model;
        item.material = material;
        item.tint = tint;
        m_list.push_back(item);
        return m_list.back();
    };
    const glm::mat4 identity(1.0f);

    add(m_seaFloor, identity, Material::Terrain).castShadow = false;
    for (size_t i = 0; i < m_islandMeshes.size(); ++i)
        add(m_islandMeshes[i], glm::translate(identity, world.sites[i].position), Material::Terrain);
    updateDetail(settings.eye, settings.levelOfDetail);
    for (const PalmGroup& group : m_palms) {
        addGroup(group.nearby, settings.instancing);
        addGroup(group.distant, settings.instancing);
    }
    for (const InstanceGroup& group : m_rocks)
        addGroup(group, settings.instancing);
    for (size_t i = 0; i < m_lighthouses.size(); ++i) {
        add(m_lighthouses[i], m_lighthouseTransforms[i], Material::Plain);
        const float pulse = 1.6f + 1.2f * std::sin(1.7f * world.time + 2.0f * static_cast<float>(i));
        add(m_lamp, glm::translate(identity, m_lampPositions[i]), Material::Emissive, glm::vec4(glm::vec3(1.0f, 0.72f, 0.3f) * pulse, 1.0f)).castShadow = false;
    }

    add(m_rails, identity, Material::Metal);
    add(m_supports, identity, Material::Plain);
    addGroup(m_ties, settings.instancing);
    for (const std::vector<Mesh>& tunnels : m_tunnels) {
        for (const Mesh& tunnel : tunnels)
            add(tunnel, identity, Material::Rock);
    }

    // Raise the riders' hands gradually.
    const float dt = glm::clamp(world.time - m_lastTime, 0.0f, 0.1f);
    m_lastTime = world.time;
    m_hands += glm::clamp((world.train.descending() ? 1.0f : 0.0f) - m_hands, -2.5f * dt, 2.5f * dt);
    const Mesh& rider = m_riders[static_cast<size_t>(std::lround(m_hands * static_cast<float>(m_riders.size() - 1)))];

    const int cars = world.train.carCount();
    for (int car = 0; car < cars; ++car) {
        if (car == 0 && settings.hideTrain)
            continue;
        const TrainCarPose pose = world.train.carPose(world.track, car);
        add(m_bogie, pose.frontBogie, Material::Metal);
        add(m_bogie, pose.rearBogie, Material::Metal);
        if (car == 0) {
            add(m_locomotive, pose.body, Material::Metal);
        } else if (car == cars - 1) {
            add(m_caboose, pose.body, Material::Plain);
        } else {
            add(m_passengerCars[car % 2], pose.body, Material::Plain);
            for (const glm::vec3& seat : models::kPassengerSeats)
                add(rider, glm::translate(pose.body, seat), Material::Plain);
        }
    }

    for (const Prop& prop : world.props) {
        RenderItem& item = add(m_models[static_cast<size_t>(prop.model)], prop.transform, prop.emissive ? Material::Emissive : Material::Plain, prop.tint);
        item.dissolve = prop.dissolve;
        item.castShadow = !prop.emissive;
    }
    m_dynamic.clear();
    m_dynamic.reserve(world.dynamicMeshes.size()); // items keep pointers into it
    for (const MeshData& data : world.dynamicMeshes) {
        m_dynamic.emplace_back(data);
        add(m_dynamic.back(), identity, Material::Plain);
    }

    if (settings.controlPoints) {
        const std::vector<ControlPoint>& points = world.track.points();
        for (size_t i = 0; i < points.size(); ++i) {
            const int index = static_cast<int>(i);
            const float size = controlPointRadius(settings, index, points[i].position) / kPointRadius;
            const glm::vec4 tint = index == settings.selectedPoint  ? glm::vec4(1.0f, 0.85f, 0.1f, 1.0f)
                                   : index == settings.hoveredPoint ? glm::vec4(1.0f, 0.45f, 0.2f, 1.0f)
                                                                    : glm::vec4(0.9f, 0.12f, 0.12f, 1.0f);
            add(m_controlPoint, glm::scale(glm::translate(identity, points[i].position), glm::vec3(size)), Material::Plain, tint).castShadow = false;
            const glm::vec3 up = points[i].up;
            const glm::vec3 side = glm::normalize(glm::cross(std::abs(up.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), up));
            const glm::mat4 m(glm::vec4(side, 0.0f), glm::vec4(up, 0.0f), glm::vec4(glm::cross(side, up), 0.0f), glm::vec4(points[i].position, 1.0f));
            add(m_controlUp, glm::scale(m, glm::vec3(size)), Material::Plain, tint).castShadow = false;
        }
    }
    return m_list;
}
