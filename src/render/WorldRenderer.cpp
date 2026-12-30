#include "render/WorldRenderer.h"

#include "core/Sweep.h"
#include "world/TrackSupports.h"
#include "world/TrainParts.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace {

const glm::vec3 kInkColor(0.075f, 0.018f, 0.170f);
constexpr float kInkCell = 0.4f;
constexpr float kPointRadius = 2.0f;

// The families of the scenery: one function makes all palms, another one all rocks. Every kind is a mesh of
// its own that is drawn with instancing. Earthworks::leavesRoom() counts on the largest ones.
constexpr std::array<models::PalmParams, 8> kPalmKinds{{ // height, lean, fronds, seed
    {9.0f, 0.12f, 7, 1}, {11.2f, 0.21f, 8, 2}, {13.4f, 0.30f, 9, 3}, {15.6f, 0.39f, 7, 4},
    {7.4f, 0.05f, 10, 5}, {10.2f, 0.44f, 5, 6}, {14.6f, 0.08f, 11, 7}, {12.2f, 0.36f, 6, 8}}};
constexpr std::array<models::RockParams, 6> kRockKinds{{ // size, roughness, seed
    {2.4f, 0.35f, 1}, {3.3f, 0.15f, 2}, {4.2f, 0.35f, 3}, {1.7f, 0.08f, 4}, {3.8f, 0.60f, 5}, {2.9f, 0.50f, 6}}};

bool sameInstances(const std::vector<Instance>& a, const std::vector<Instance>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Instance& x, const Instance& y) { return x.model == y.model && x.color == y.color; });
}

float randomIn(std::minstd_rand& rng, float lo, float hi)
{
    return std::uniform_real_distribution<float>(lo, hi)(rng);
}

// True when the part of the track that differs between before and after comes near a site.
bool changedNear(const IslandSite& site, const models::Island& island, const Track& before, const Track& after)
{
    const std::vector<ControlPoint>& old = before.points();
    const std::vector<ControlPoint>& now = after.points();
    const size_t n = now.size();
    if (old.size() != n || before.curveType() != after.curveType())
        return true;
    const float reach = island.reach + 10.0f;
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

} // namespace

float controlPointRadius(const WorldViewSettings& settings, int index, const glm::vec3& position)
{
    const float radius = std::max(kPointRadius, settings.minPointSize * glm::distance(settings.eye, position));
    return index == settings.selectedPoint ? 1.3f * radius : radius;
}

WorldRenderer::WorldRenderer(const World& world, const std::string& stickerFolder)
    : m_seaFloor(models::seaFloor(kWaterHalfSize, kSeaFloorY, 5)),
      m_controlPoint(models::sphere(kPointRadius, 16, glm::vec3(1.0f))),
      m_controlUp(models::cylinder(0.35f, 0.35f, 5.0f, 8, glm::vec3(1.0f))),
      m_locomotive(models::locomotive()),
      m_caboose(models::caboose()),
      m_stickerBook(stickerFolder)
{
    m_passengerCars[0] = Mesh(models::passengerCar({0.80f, 0.62f, 0.36f}));
    m_passengerCars[1] = Mesh(models::passengerCar({0.62f, 0.09f, 0.12f}));
    const std::array<MeshData, kTrainParts> parts{{models::bogie(), models::wheelset(), models::driveWheelset(), models::driveFrame(),
                                                   models::sideRod(), models::mainRod(), models::pistonRod(),
                                                   models::riderBody(), models::riderUpperArms(), models::riderForearms()}};
    for (size_t i = 0; i < parts.size(); ++i) {
        m_trainParts[i].mesh = Mesh(parts[i]);
        m_trainParts[i].material = i < kRiderBody ? Material::Metal : Material::Plain;
    }

    const std::array<MeshData, 3> gull{{models::gullBody(), models::gullInnerWing(), models::gullOuterWing()}};
    for (size_t i = 0; i < gull.size(); ++i) {
        m_gullParts[i].mesh = Mesh(gull[i]);
        m_gullParts[i].castShadow = false; // too small and too high up to be worth a pass of their own
    }

    const std::array<MeshData, 4> afloat{{models::sailboat(), models::sails(), models::buoy(), models::buoyLamp()}};
    for (size_t i = 0; i < afloat.size(); ++i) {
        m_boatParts[i].mesh = Mesh(afloat[i]);
        m_boatParts[i].castShadow = false; // the sea shows none
    }

    const auto model = [this](ModelId id) -> Mesh& { return m_models[static_cast<size_t>(id)]; };
    model(ModelId::Treasure) = Mesh(models::treasure());
    model(ModelId::FlyingFish) = Mesh(models::flyingFish());
    model(ModelId::FlyingFishWing) = Mesh(models::flyingFishWing());
    model(ModelId::RepairKit) = Mesh(models::repairKit());
    model(ModelId::SpreadShot) = Mesh(models::spreadShot());
    model(ModelId::DoubleScore) = Mesh(models::doubleScore());
    model(ModelId::BonusRing) = Mesh(models::bonusRing());
    model(ModelId::Bullet) = Mesh(models::bullet());
    model(ModelId::TurretBase) = Mesh(models::turretBase());
    model(ModelId::TurretBarrel) = Mesh(models::turretBarrel());
    model(ModelId::GunBarrels) = Mesh(models::gunBarrels());
    model(ModelId::Marker) = Mesh(models::sphere(1.0f, 20, glm::vec3(1.0f)));
    model(ModelId::BossEye) = Mesh(models::bossEye());
    model(ModelId::BossPupil) = Mesh(models::bossPupil());
    model(ModelId::BossLid) = Mesh(models::bossLid());
    model(ModelId::BossBrow) = Mesh(models::bossBrow());
    model(ModelId::TargetRing) = Mesh(models::targetRing());
    model(ModelId::VortexHeart) = Mesh(models::vortexHeart());
    model(ModelId::WaterSpout) = Mesh(models::waterSpout());
    model(ModelId::Barrel) = Mesh(models::barrel());
    model(ModelId::Planks) = Mesh(models::planks());
    model(ModelId::Lifebuoy) = Mesh(models::lifebuoy());

    buildSites(world);
}

void WorldRenderer::buildSites(const World& world)
{
    m_palms.resize(kPalmKinds.size());
    m_rocks.resize(kRockKinds.size());
    for (size_t i = 0; i < kPalmKinds.size(); ++i) {
        models::PalmParams params = kPalmKinds[i];
        PalmGroup& group = m_palms[i];
        for (InstanceGroup* level : {&group.nearby, &group.distant}) {
            params.coarse = level == &group.distant;
            const models::Palm palm = models::palm(params);
            level->mesh = Mesh(palm.mesh);
            level->sways = true;
            level->crown = palm.crown;
        }
    }
    for (size_t i = 0; i < kRockKinds.size(); ++i) {
        InstanceGroup& group = m_rocks[i];
        group.mesh = Mesh(models::rock(kRockKinds[i]));
        group.material = Material::Rock;
    }

    m_flags.mesh = Mesh(models::flag());
    m_flags.sways = true;
    m_flags.castShadow = false;
    m_plants.resize(world.sites.size());
    for (size_t siteIndex = 0; siteIndex < world.sites.size(); ++siteIndex) {
        const IslandSite& site = world.sites[siteIndex];
        m_islands.push_back(models::island(site.params));
        const models::Island& island = m_islands.back();
        m_islandMeshes.emplace_back(island.mesh);

        std::minstd_rand rng(site.params.seed * 7919u + 1u);
        const float reach = site.params.radius;
        const auto scatter = [&](int count, bool palms, size_t kinds, float lowest, float highest, float maxSlope, float sink) {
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
                Plant plant;
                plant.kind = static_cast<size_t>(rng()) % kinds;
                plant.palm = palms;
                plant.local = {x, z};
                plant.instance = {m, glm::vec4(shade, shade, shade, 1.0f)};
                m_plants[siteIndex].push_back(plant);
                ++placed;
            }
        };
        scatter(site.palms, true, kPalmKinds.size(), 1.5f, 0.6f * site.params.height, 0.6f, 0.3f);
        scatter(site.rocks, false, kRockKinds.size(), -4.0f, 2.0f, 2.0f, 0.4f);

        if (site.lighthouseHeight > 0.0f) {
            const models::LighthouseParams params = site.lighthouse();
            m_lighthouses.emplace_back(models::lighthouse(params));
            const glm::vec3 base = site.position + glm::vec3(0.0f, island.height(0.0f, 0.0f) - 0.8f, 0.0f);
            m_lighthouseTransforms.push_back(glm::translate(glm::mat4(1.0f), base));
            m_lampPositions.push_back(base + models::lighthouseLamp(params));
            m_lighthouseSites.push_back(siteIndex);
        }
    }
    m_works.resize(world.sites.size());
    m_tunnels.resize(world.sites.size());
    m_siteCleared.assign(world.sites.size(), 0);
}

// Collects what is not in the way of the track.
void WorldRenderer::placePlants()
{
    for (PalmGroup& group : m_palms) {
        group.all.clear();
        group.isDistant.clear(); // makes updateDetail() fill the buffers again
    }
    for (InstanceGroup& group : m_rocks)
        group.instances.clear();
    for (const std::vector<Plant>& plants : m_plants) {
        for (const Plant& plant : plants) {
            if (!plant.visible)
                continue;
            Instance instance = plant.instance;
            instance.model[3].y += plant.raised;
            (plant.palm ? m_palms[plant.kind].all : m_rocks[plant.kind].instances).push_back(instance);
        }
    }
    for (InstanceGroup& group : m_rocks)
        group.mesh.setInstances(group.instances);

    m_flags.instances.clear();
    for (size_t i = 0; i < m_lighthouses.size(); ++i) {
        if (m_siteCleared[m_lighthouseSites[i]])
            continue;
        // On the ball of the roof, in the direction of the wind.
        const float height = (m_lampPositions[i].y - m_lighthouseTransforms[i][3].y) / models::lighthouseLamp({1.0f}).y;
        glm::mat4 m = glm::translate(m_lighthouseTransforms[i], {0.0f, 1.11f * height, 0.0f});
        m = glm::rotate(m, std::atan2(kWindDirection.x, kWindDirection.y), glm::vec3(0.0f, 1.0f, 0.0f));
        m_flags.instances.push_back({glm::scale(m, glm::vec3(0.15f * height)), glm::vec4(1.0f)});
    }
    m_flags.mesh.setInstances(m_flags.instances);
}

void WorldRenderer::rebuildTrack(const World& world, bool adaptive, int fewerSamples)
{
    const TrackSamples samples(world.track);
    bool moved = false;
    for (size_t i = 0; i < m_islands.size(); ++i) {
        if (m_trackRevision == 0 || changedNear(world.sites[i], m_islands[i], m_groundTrack, world.track)) {
            rebuildGround(world, samples, i);
            moved = true;
        }
    }
    if (moved)
        placePlants();
    m_groundTrack = world.track;

    SupportLand land;
    for (size_t i = 0; i < m_islands.size(); ++i)
        land.add(*m_works[i], world.sites[i].position, m_islands[i].reach, world.sites[i].lighthouseHeight);
    TrackMeshOptions options;
    options.adaptive = adaptive;
    options.fewerSamples = fewerSamples;
    options.supportBaseY = kSeaFloorY;
    options.land = &land;
    options.gapBegin = world.gapBegin;
    options.gapEnd = world.gapEnd;
    const TrackMesh mesh = buildTrackMesh(world.track, options);
    m_rails = Mesh(mesh.rails);
    m_railSamples = mesh.railSamples;
    m_marks.clear();
    m_supports = Mesh(mesh.supports);
    m_ties.mesh = Mesh(mesh.tie);
    m_ties.instances.clear();
    for (const glm::mat4& tie : mesh.tieInstances)
        m_ties.instances.push_back({tie, glm::vec4(1.0f)});
    m_ties.mesh.setInstances(m_ties.instances);

    m_trackRevision = world.track.revision();
    m_gapBegin = world.gapBegin;
    m_gapEnd = world.gapEnd;
    m_adaptive = adaptive;
    m_fewerSamples = fewerSamples;
}

// The terrain of one island with its cuttings and tunnels, and the plants on it.
void WorldRenderer::rebuildGround(const World& world, const TrackSamples& track, size_t site)
{
    const models::Island& island = m_islands[site];
    const Earthworks& works = m_works[site].emplace(track, island, world.sites[site].position);
    m_islandMeshes[site] = Mesh(models::reshapeIsland(island, works));

    std::vector<TunnelMeshes>& tunnels = m_tunnels[site];
    tunnels.clear();
    unsigned seed = 11u + 101u * static_cast<unsigned>(site); // no two portals look the same
    for (const Earthworks::Tunnel& tunnel : works.tunnels()) {
        MeshData rock;
        for (const Earthworks::Portal& portal : tunnel.portals) {
            const auto ground = [&](float x, float z) { return works.groundAround(portal, x, z); };
            rock.append(models::tunnelPortal(works.shape(), portal.roll, ground, seed), portal.matrix());
            seed += 17u;
        }
        const std::vector<glm::mat4> sections = works.sections(tunnel);
        TunnelMeshes meshes;
        meshes.rock = Mesh(rock);
        meshes.bones = Mesh(models::whaleBones(works.shape(), works.ribs(tunnel)));
        meshes.lining = Mesh(models::tunnelLining(works.shape(), sections));
        meshes.floor = Mesh(models::tunnelFloor(works.shape(), sections));
        tunnels.push_back(std::move(meshes));
    }

    const float tower = world.sites[site].lighthouseHeight;
    m_siteCleared[site] = tower > 0.0f && !works.leavesLighthouse(tower);

    for (Plant& plant : m_plants[site]) {
        const glm::vec2 p = plant.local;
        const float ground = works.height(p);
        plant.raised = ground - island.height(p.x, p.y);
        plant.visible = plant.palm ? works.leavesRoom(p, 4.0f, 16.0f) : works.leavesRoom(p, 4.0f, 4.0f);
        if (plant.visible && plant.raised > 0.0f && plant.palm) { // no palms on the cliffs of a new hill
            const glm::vec2 slope(works.height(p + glm::vec2(1.0f, 0.0f)) - ground, works.height(p + glm::vec2(0.0f, 1.0f)) - ground);
            plant.visible = glm::length(slope) < 0.8f;
        }
    }
}

void WorldRenderer::loadCreatures(int detail)
{
    m_models[static_cast<size_t>(ModelId::SeaMonster)] = Mesh(models::seaMonster(detail));
    m_models[static_cast<size_t>(ModelId::BossHead)] = Mesh(models::bossSkull(detail));
    m_models[static_cast<size_t>(ModelId::BossJaw)] = Mesh(models::bossJaw(detail));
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
    item.castShadow = group.castShadow;
    item.sways = group.sways;
    item.crown = group.crown;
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

void WorldRenderer::addMoving(InstanceGroup& group, std::vector<Instance>& instances, bool instancing)
{
    if (!sameInstances(group.instances, instances)) { // a standing train keeps its cached shadow
        group.instances = std::move(instances);
        group.mesh.setInstances(group.instances);
    }
    addGroup(group, instancing);
}

void WorldRenderer::addBuilt(const World& world)
{
    using Surface = BuiltModel::Surface;
    std::map<std::shared_ptr<const MeshData>, Mesh> meshes; // those that are still in use
    for (const BuiltModel& built : world.built) {
        if (auto known = m_built.extract(built.mesh))
            meshes.insert(std::move(known));
        const Mesh& mesh = meshes.try_emplace(built.mesh, *built.mesh).first->second;
        RenderItem item;
        item.mesh = &mesh;
        item.model = built.transform;
        item.material = built.surface == Surface::Ground ? Material::Terrain : built.surface == Surface::Rock ? Material::Rock : Material::Plain;
        item.sways = built.surface == Surface::Palm;
        item.crown = built.crown;
        m_list.push_back(item);
    }
    m_built = std::move(meshes);
}

void WorldRenderer::addTrain(const World& world, const WorldViewSettings& settings)
{
    const auto add = [this](const Mesh& mesh, const glm::mat4& model, Material material) {
        RenderItem item;
        item.mesh = &mesh;
        item.model = model;
        item.material = material;
        m_list.push_back(item);
    };
    std::array<std::vector<Instance>, kTrainParts> parts;
    const auto place = [&parts](TrainPart part, const glm::mat4& model) { parts[part].push_back({model, glm::vec4(1.0f)}); };

    const int cars = world.train.carCount();
    for (int car = 0; car < cars; ++car) {
        if (car == 0 && settings.hideTrain)
            continue;
        const TrainCarPose pose = world.train.carPose(world.track, car);
        const RunningGear gear = runningGear(pose, car == 0);
        place(kBogie, pose.frontBogie);
        for (size_t i = 0; i < gear.wheelsets.size(); ++i)
            place(car == 0 && i >= 2 ? kDriveWheelset : kWheelset, gear.wheelsets[i]);
        if (car == 0) {
            add(m_locomotive, pose.body, Material::Metal);
            place(kDriveFrame, pose.body);
            for (size_t side = 0; side < 2; ++side) {
                place(kSideRod, gear.sideRods[side]);
                place(kMainRod, gear.mainRods[side]);
                place(kPistonRod, gear.pistonRods[side]);
            }
            continue;
        }
        place(kBogie, pose.rearBogie);
        if (car == cars - 1) {
            add(m_caboose, pose.body, Material::Plain);
            continue;
        }
        add(m_passengerCars[car % 2], pose.body, Material::Plain);
        for (size_t i = 0; i < models::kPassengerSeats.size(); ++i) {
            // The hands go up row by row, from the front of the train to its end, and wave there.
            constexpr float kDelay = 0.5f; // share of the time that it takes to reach the last row
            const float row = (static_cast<float>(car - 1) + static_cast<float>(i / 2) / 3.0f) / static_cast<float>(cars - 2);
            const float raised = glm::smoothstep(0.0f, 1.0f, (world.train.handsUp() - kDelay * row) / (1.0f - kDelay));
            const float waving = 0.07f * raised * std::sin(9.0f * world.time + 2.4f * static_cast<float>(i) + 1.1f * static_cast<float>(car));
            const glm::mat4 seat = glm::translate(pose.body, models::kPassengerSeats[i]);
            const RiderPose arms = riderPose(seat, raised + waving);
            place(kRiderBody, seat);
            place(kUpperArms, arms.upperArms);
            place(kForearms, arms.forearms);
        }
    }
    for (size_t i = 0; i < parts.size(); ++i)
        addMoving(m_trainParts[i], parts[i], settings.instancing);
}

// Only a sticker that has changed is cut out again, which is the one that the mouse drags.
void WorldRenderer::addStickers(const World& world, const WorldViewSettings& settings)
{
    m_stickers.resize(world.stickers.size());
    for (size_t i = 0; i < world.stickers.size(); ++i) {
        const Sticker& sticker = world.stickers[i];
        CutSticker& cut = m_stickers[i];
        if (cut.mesh.empty() || cut.sticker != sticker) {
            cut.sticker = sticker;
            cut.mesh = Mesh(stickers::cutOut(stickers::carBody(sticker.body), sticker));
        }
        const std::optional<int> car = stickers::carOfBody(sticker.body, world.train.carCount());
        const Texture* picture = m_stickerBook.find(sticker.picture);
        if (!car || !picture || (*car == 0 && settings.hideTrain))
            continue;
        RenderItem item;
        item.mesh = &cut.mesh;
        item.model = world.train.carPose(world.track, *car).body;
        item.material = Material::Sticker;
        item.castShadow = false; // the car below it does
        item.picture = picture;
        item.layer = static_cast<int>(i);
        m_list.push_back(item);
    }
}

void WorldRenderer::addFlock(const World& world, bool instancing)
{
    std::array<std::vector<Instance>, 3> parts;
    for (const Gull& gull : world.flock.gulls()) {
        const GullPose pose = gullPose(gull);
        parts[0].push_back({pose.body, glm::vec4(1.0f)});
        for (size_t side = 0; side < 2; ++side) {
            parts[1].push_back({pose.innerWings[side], glm::vec4(1.0f)});
            parts[2].push_back({pose.outerWings[side], glm::vec4(1.0f)});
        }
    }
    for (size_t i = 0; i < parts.size(); ++i)
        addMoving(m_gullParts[i], parts[i], instancing);
}

void WorldRenderer::addBoats(const World& world, const WorldViewSettings& settings)
{
    constexpr float kMirrored = 170.0f; // further from the eye the waves tear their mirror images to pieces
    static const std::array<glm::vec4, 4> kSailColors{{{1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 0.55f, 0.18f, 1.0f}, {0.30f, 0.85f, 0.80f, 1.0f}, {1.0f, 0.80f, 0.30f, 1.0f}}};
    std::array<std::vector<Instance>, 4> parts;
    std::array<float, 4> nearest;
    nearest.fill(kMirrored);
    const auto place = [&](size_t part, const glm::mat4& model, const glm::vec4& color) {
        parts[part].push_back({model, color});
        nearest[part] = std::min(nearest[part], glm::distance(glm::vec3(model[3]), settings.eye));
    };
    const std::array<Boat, Boats::kCount>& boats = world.boats.boats();
    for (size_t i = 0; i < boats.size(); ++i) {
        place(0, boats[i].hull, glm::vec4(1.0f));
        place(1, boats[i].sails, kSailColors[i % kSailColors.size()]);
    }
    for (const Buoy& buoy : world.boats.buoys()) {
        place(2, buoy.pose, glm::vec4(1.0f));
        place(3, buoy.pose, glm::vec4(glm::vec3(0.35f + 0.65f * buoy.light), 1.0f));
    }
    for (size_t i = 0; i < parts.size(); ++i) {
        const size_t first = m_list.size();
        addMoving(m_boatParts[i], parts[i], settings.instancing);
        for (size_t k = first; k < m_list.size(); ++k)
            m_list[k].reflected = nearest[i] < kMirrored;
    }
}

const RenderList& WorldRenderer::build(const World& world, const WorldViewSettings& settings)
{
    const bool compare = settings.samplePoints && settings.compareSampling && settings.adaptiveRails &&
                         world.track.curveType() != CurveType::Linear; // which has no bends to cut
    const int fewerSamples = compare ? settings.fewerSamples : 1;
    if (world.track.revision() != m_trackRevision || settings.adaptiveRails != m_adaptive || fewerSamples != m_fewerSamples ||
        world.gapBegin != m_gapBegin || world.gapEnd != m_gapEnd)
        rebuildTrack(world, settings.adaptiveRails, fewerSamples);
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

    add(m_seaFloor, glm::translate(identity, {world.seaCenter.x, 0.0f, world.seaCenter.y}), Material::Terrain).castShadow = false;
    for (size_t i = 0; i < m_islandMeshes.size(); ++i)
        add(m_islandMeshes[i], glm::translate(identity, world.sites[i].position), Material::Terrain);
    updateDetail(settings.eye, settings.levelOfDetail);
    for (const PalmGroup& group : m_palms) {
        addGroup(group.nearby, settings.instancing);
        addGroup(group.distant, settings.instancing);
    }
    for (const InstanceGroup& group : m_rocks)
        addGroup(group, settings.instancing);
    addGroup(m_flags, settings.instancing);
    m_lamps.clear();
    for (size_t i = 0; i < m_lighthouses.size(); ++i) {
        if (m_siteCleared[m_lighthouseSites[i]])
            continue;
        m_lamps.push_back(m_lampPositions[i]);
        add(m_lighthouses[i], m_lighthouseTransforms[i], Material::Plain);
    }

    add(m_rails, identity, Material::Rail);
    if (settings.samplePoints) {
        if (m_marks.empty() || m_marks.comparing() != compare)
            m_marks.measure(world.track, m_railSamples, compare);
        if (!settings.flatMarks)
            m_marks.append(m_list, settings.eye, settings.minPointSize);
    } else if (!m_marks.empty()) {
        m_marks.clear();
    }
    add(m_supports, identity, Material::Plain);
    addGroup(m_ties, settings.instancing);
    for (size_t i = 0; i < m_tunnels.size(); ++i) {
        const glm::mat4 island = glm::translate(identity, world.sites[i].position);
        for (const TunnelMeshes& tunnel : m_tunnels[i]) {
            add(tunnel.rock, island, Material::Terrain);
            add(tunnel.bones, island, Material::Plain);
            add(tunnel.lining, island, Material::Cave);
            add(tunnel.floor, island, Material::Plain);
        }
    }

    const size_t firstOfTrain = m_list.size();
    addTrain(world, settings);
    addStickers(world, settings);
    for (size_t i = firstOfTrain; i < m_list.size(); ++i)
        m_list[i].seeThrough = true;
    addFlock(world, settings.instancing);
    if (settings.boats)
        addBoats(world, settings);

    constexpr int kForgetAfter = 600;
    for (auto it = m_propMeshes.begin(); it != m_propMeshes.end();)
        it = ++it->second.unused > kForgetAfter ? m_propMeshes.erase(it) : std::next(it);
    for (const Prop& prop : world.props) {
        glm::mat4 transform = prop.transform;
        if (prop.mesh) {
            PropMesh& own = m_propMeshes[prop.mesh.get()]; // the items may keep pointers: a map does not move its elements
            if (!own.data) {
                own.data = prop.mesh;
                own.mesh = Mesh(*prop.mesh);
            }
            own.unused = 0;
            RenderItem& item = add(own.mesh, transform, prop.emissive ? Material::Emissive : Material::Plain, prop.tint);
            item.dissolve = prop.dissolve;
            item.creature = prop.creature;
            item.castShadow = !prop.emissive;
            continue;
        }
        if (settings.onlooker && prop.model == ModelId::Bullet) {
            const float size = glm::smoothstep(10.0f, 50.0f, glm::distance(settings.eye, glm::vec3(transform[3])));
            if (size < 0.01f)
                continue;
            transform = glm::scale(transform, glm::vec3(size));
        }
        RenderItem& item = add(m_models[static_cast<size_t>(prop.model)], transform, prop.emissive ? Material::Emissive : Material::Plain, prop.tint);
        item.dissolve = prop.dissolve;
        item.rage = prop.model >= ModelId::BossHead && prop.model <= ModelId::BossBrow ? world.bossRage : 0.0f;
        item.creature = prop.model >= ModelId::SeaMonster && prop.model <= ModelId::BossBrow;
        item.castShadow = !prop.emissive;
    }
    m_dynamic.clear();
    m_dynamic.reserve(world.dynamicMeshes.size()); // items keep pointers into it
    for (const MeshData& data : world.dynamicMeshes) {
        m_dynamic.emplace_back(data);
        RenderItem& item = add(m_dynamic.back(), identity, Material::Plain);
        item.rage = world.bossRage;
        item.creature = true;
    }
    addBuilt(world);
    if (!world.ink.empty()) {
        m_ink = Mesh(m_inkSurface.polygonise(world.ink, kInkCell, kInkColor));
        add(m_ink, identity, Material::Ink);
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
