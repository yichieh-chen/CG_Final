// The guided tour without a window: its table, its cameras, its keys, and that it gives everything back.
#include "app/FramePacer.h"
#include "app/Tour.h"
#include "app/TourCaption.h"
#include "check.h"
#include "core/Assets.h"
#include "game/Terrain.h"
#include "game/Vortex.h"

#include <glm/glm.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr float kLongestTour = 185.0f; // seconds
constexpr float kShortTour = 167.0f;   // the video is made of it, and may take 180
constexpr size_t kItems = 14;          // of the grading sheet, those that the program works for

// The world moves, but nothing is drawn or heard and no round is played.
class QuietStage final : public tour::Stage {
public:
    QuietStage(World& world, Camera& camera, const bool& chaseView) : m_world(world), m_camera(camera), m_chaseView(chaseView) {}

    void simulate(float dt) override
    {
        m_world.time += dt;
        m_world.train.update(m_world.track, dt);
        m_world.flock.update(m_world, dt);
        m_world.weather.update(dt);
        m_camera.update(dt);
    }
    void mute(bool on) override { muted = on; }
    void tidyUp() override { whirlpool = false; }
    void setQuality(Quality level) override { quality = level; }
    int railSamples() const override { return 0; }
    PassView shownView() const override { return m_chaseView ? gunView : m_camera.view(16.0f / 9.0f); }
    void playAct(SeaTrainRules::Act) override { playing = true; }
    const BossFight& boss() const override { return m_boss; }
    void stopPlaying() override { playing = false; }
    void throwStone(const glm::vec3& where, float) override { stones.push_back(where); }
    void openWhirlpool(const glm::vec3& where) override
    {
        whirlpool = true;
        hole = where;
    }
    void explode(const glm::vec3& where) override { m_world.flock.scare(where, 80.0f); }
    void shatterCreature() override {}

    Quality quality = Quality::High;
    bool muted = false;
    bool playing = false;
    bool whirlpool = false;
    glm::vec3 hole{0.0f};
    std::vector<glm::vec3> stones;
    PassView gunView;

private:
    World& m_world;
    Camera& m_camera;
    const bool& m_chaseView;
    BossFight m_boss;
};

struct Program {
    World world;
    Camera camera;
    bool chaseView = false;
    WaterSettings water;
    PostSettings post;
    WorldViewSettings view;
    ShowcaseSettings showcase;
    SketchTool sketch;
    bool headlight = true;
    bool shadows = true;
    bool parallax = true;
    bool rockRelief = true;
    bool cachedShadows = true;
    Settings settings;
    SceneStats stats;
    QuietStage stage{world, camera, chaseView};
    Tour tour;

    explicit Program(tour::Cut cut = tour::Cut::Full)
        : tour(tour::Targets{world, camera, chaseView, water, post, view, showcase, sketch, headlight, shadows, parallax, rockRelief,
                            {{"Instancing", "", &view.instancing}, {"Cached static shadows", "", &cachedShadows}, {"Half-size reflection", "", &water.halfReflection}},
                            settings, stats, stage}, cut)
    {
        world.loadStartTrack();
    }

    void run(int steps)
    {
        for (int i = 0; i < steps; ++i)
            tour.update(kDt);
    }
    void order(Tour::Command command)
    {
        tour.order(command);
        tour.update(kDt);
    }
    glm::vec3 eye() const { return camera.view(16.0f / 9.0f).eye; }
};

// Everything that the tour changes, as one row of numbers.
std::vector<float> describe(const Program& p)
{
    std::vector<float> row;
    const auto add = [&row](auto... values) { (row.push_back(static_cast<float>(values)), ...); };
    const auto addPoint = [&add](const glm::vec3& v) { add(v.x, v.y, v.z); };
    const World& w = p.world;
    add(w.track.curveType(), w.track.points().size());
    for (const ControlPoint& point : w.track.points())
        addPoint(point.position);
    const Train& train = w.train;
    add(train.position(), train.speed(), train.boost, train.cruiseSpeed, train.carCount(), train.running, train.useArcLength, train.usePhysics);
    for (const Gull& gull : w.flock.gulls())
        addPoint(gull.position);
    for (const Boat& boat : w.boats.boats())
        add(boat.position.x, boat.position.y, boat.heading);
    add(w.boats.buoys().size(), w.bossRage, train.lean);
    add(w.weather.mood(), w.weather.dusk(), w.weather.storm(), w.time, w.gapBegin, w.gapEnd);
    add(w.props.size(), w.dynamicMeshes.size(), w.built.size(), w.ink.size());
    const CameraPose pose = p.camera.pose();
    addPoint(pose.target);
    add(p.camera.mode, pose.yaw, pose.pitch, pose.distance, p.chaseView);
    add(p.water.sineWaves, p.water.heightMap, p.water.waveEquation, p.water.sceneReflection, p.water.sceneRefraction, p.water.caustics);
    add(p.water.sineAmplitude, p.water.heightMapStrength, p.water.tileCulling, p.water.halfReflection, p.water.throttleCaustics);
    add(p.post.bands, p.post.dots, p.post.outline, p.post.bloom, p.post.bloomStrength, p.post.dash, p.post.dashStrength, p.post.exposure);
    add(p.view.controlPoints, p.view.selectedPoint, p.view.adaptiveRails, p.view.samplePoints, p.view.compareSampling, p.view.levelOfDetail, p.view.instancing);
    add(p.showcase.visible, p.showcase.creature, p.showcase.compareLevels, p.showcase.wireframe);
    add(p.sketch.active(), p.headlight, p.shadows, p.parallax, p.rockRelief, p.cachedShadows, p.stage.quality, p.stage.muted, p.stage.playing, p.stage.whirlpool);
    return row;
}

// As if somebody had worked with the program for a while: nothing is as the tour wants it.
void useProgram(Program& p)
{
    p.world.track.setCurveType(CurveType::Cardinal);
    p.world.track.setPoints({{{60.0f, 9.0f, 0.0f}}, {{0.0f, 14.0f, 70.0f}}, {{-80.0f, 20.0f, 0.0f}}, {{-20.0f, 11.0f, -75.0f}}, {{50.0f, 8.0f, -60.0f}}});
    p.world.train.setCarCount(2);
    p.world.train.cruiseSpeed = 17.0f;
    p.world.train.usePhysics = true;
    p.world.train.running = true;
    p.world.train.place(p.world.track, 42.0f);
    p.world.weather.goTo(Weather::Mood::Storm);
    for (int i = 0; i < 90; ++i)
        p.stage.simulate(kDt);
    p.world.boats.update(p.world, [](const glm::vec2&) { return -10.0f; }, [](const glm::vec2&) { return 0.0f; }, kDt);
    p.camera.setOrbit({10.0f, 5.0f, -8.0f}, 1.2f, 0.4f, 77.0f);
    p.camera.mode = CameraMode::TopDown;
    p.chaseView = true;
    p.water.sineWaves = p.water.halfReflection = false;
    p.water.sineAmplitude = 0.7f;
    p.post.bloom = p.post.dots = false;
    p.post.exposure = 1.3f;
    p.view.selectedPoint = 2;
    p.view.adaptiveRails = p.view.instancing = false;
    p.showcase.visible = true;
    p.showcase.creature = 1;
    p.sketch.cancel();
    p.headlight = p.rockRelief = p.cachedShadows = false;
    p.settings.quality = p.stage.quality = Quality::Medium;
}

// Whether the parts of a stop fit into its time.
void checkStop(const tour::Stop& stop)
{
    CHECK(stop.picture > 0.5f && stop.picture < stop.seconds);
    CHECK(std::strlen(stop.look) > 0 && std::strlen(stop.look) <= 70); // read in one glance
    CHECK(std::filesystem::exists(assetPath(std::string("tracks/") + stop.track)));
    CHECK(!stop.ready || stop.warmUpLimit > stop.warmUp);

    CHECK(!stop.shots.empty() && stop.shots.front().at == 0.0f);
    float last = 0.0f;
    for (const tour::Shot& shot : stop.shots) {
        CHECK(shot.at >= last && shot.at < stop.seconds);
        last = shot.at;
        CHECK(shot.view == tour::View::Gun || !shot.keys.empty());
        for (size_t i = 1; i < shot.keys.size(); ++i)
            CHECK(shot.keys[i].at > shot.keys[i - 1].at);
    }
    last = 0.0f;
    for (const tour::Cue& cue : stop.cues) {
        CHECK(cue.at >= last && cue.at < stop.seconds);
        last = cue.at;
    }
}

// Those of the grading sheet that the stops name.
std::set<std::string> itemsOf(const std::vector<tour::Stop>& stops)
{
    std::set<std::string> items;
    for (const tour::Stop& stop : stops) {
        items.insert(stop.item);
        for (const tour::Cue& cue : stop.cues) {
            if (cue.item)
                items.insert(cue.item);
        }
    }
    return items;
}

void testTable(const std::vector<tour::Stop>& stops)
{
    float total = 0.0f;
    std::string tags;
    for (const tour::Stop& stop : stops) {
        checkStop(stop);
        total += stop.length();
        CHECK(stop.pace == 1.0f && stop.seconds >= 7.0f && stop.seconds <= 12.0f);
        for (const tour::Cue& cue : stop.cues)
            tags += cue.tag + "\n";
    }
    CHECK(total <= kLongestTour);
    CHECK(itemsOf(stops).size() == kItems);

    // What has to be shown, by the words that stand beside it.
    for (const char* tag : {"LINEAR", "CARDINAL", "B-SPLINE", "INTERPOLATING", "ARC LENGTH OFF", "ARC LENGTH ON", "WHEELS", "GRAVITY", "TOP VIEW", "TRAIN VIEW",
                            "DRAW A LINE", "SINE WAVES", "HEIGHT MAP", "WAVE EQUATION", "REFLECTION", "REFRACTION", "CAUSTICS", "FLAT BANDS", "HALFTONE DOTS",
                            "WHIRLPOOL", "INK LINES", "SPEED LINES", "NORMAL MAP", "PARALLAX", "HEADLIGHT", "METABALL", "PIXEL SHATTER", "SKY", "BLOOM", "ALL TRICKS OFF",
                            "QUALITY", "ADAPTIVE SPACING", "TUNNEL AND RIBS", "6 LIGHTHOUSES", "6 PALMS", "6 ROCKS", "ISLAND", "LIGHTHOUSE", "L-SYSTEM", "LEVELS 0 TO 3", "WIREFRAME", "FLOCK",
                            "STEAM", "SPRAY", "FIRE", "HANDS UP", "DUSK", "STORM", "COMPUTER PLAYER", "INVERSE KINEMATICS", "BROKEN", "MENDED"}) {
        if (tags.find(tag) == std::string::npos)
            std::fprintf(stderr, "no stop shows %s\n", tag);
        CHECK(tags.find(tag) != std::string::npos);
    }
}

// The short cut has time to read every stop, and still has every item: the video is made of it.
void testShortCut(const std::vector<tour::Stop>& stops)
{
    float total = 0.0f;
    std::string tags;
    for (const tour::Stop& stop : stops) {
        checkStop(stop);
        total += stop.length();
        CHECK(stop.length() >= 5.0f && stop.pace <= 1.3f);
        for (const tour::Cue& cue : stop.cues)
            tags += cue.tag + "\n";
    }
    CHECK(total >= 100.0f && total <= kShortTour);
    CHECK(itemsOf(stops).size() == kItems);
    for (const char* tag : {"DRAW A LINE", "INTERPOLATING", "ARC LENGTH ON", "WHEELS", "GRAVITY", "HANDS UP", "TRAIN VIEW", "SINE WAVES", "HEIGHT MAP",
                            "WAVE EQUATION", "REFLECTION", "REFRACTION", "INK LINES", "PARALLAX", "METABALL", "PIXEL SHATTER", "ALL TRICKS OFF", "ADAPTIVE SPACING", "TUNNEL AND RIBS", "6 LIGHTHOUSES", "6 PALMS", "6 ROCKS", "LIGHTHOUSE", "L-SYSTEM",
                            "LEVELS 0 TO 3", "FLOCK", "STEAM", "SPRAY", "FIRE", "STORM", "COMPUTER PLAYER", "INVERSE KINEMATICS", "MENDED"})
        CHECK(tags.find(tag) != std::string::npos);
}

void testTexts(const std::vector<tour::Stop>& stops)
{
    ImGui::NewFrame();
    for (const tour::Stop& stop : stops) {
        for (const ImVec2 size : {ImVec2(1280.0f, 720.0f), ImVec2(1920.0f, 1080.0f), ImVec2(1024.0f, 768.0f)}) {
            if (!tour::fits(stop, size.x, size.y))
                std::fprintf(stderr, "no room for the words of %s\n", stop.title);
            CHECK(tour::fits(stop, size.x, size.y));
        }
    }
    CHECK(tour::captionHeight(1280.0f, 720.0f) < 0.25f * 720.0f);
    ImGui::EndFrame();
}

// The camera is in the open, over the sea and clear of rails and cars, or it has been sent into a tunnel:
// then it is between the walls, above the rails and clear of the train. Only the train view rides on them.
void checkCamera(const Program& p, const Terrain& terrain)
{
    const tour::Stop& stop = p.tour.stops()[static_cast<size_t>(p.tour.stop())];
    if (stop.act || p.camera.mode != CameraMode::Orbit) // without a boss there is no telling
        return;
    const glm::vec3 eye = p.eye();
    const World& world = p.world;
    float rails = 1e9f;
    float place = 0.0f; // the nearest one
    for (float s = 0.0f; s < world.track.length(); s += 1.5f) {
        const float distance = glm::distance(eye, world.track.frameAt(s).position);
        if (distance < rails) {
            rails = distance;
            place = s;
        }
    }
    float cars = 1e9f;
    for (int car = 0; car < world.train.carCount(); ++car)
        cars = std::min(cars, glm::distance(eye, world.train.carPose(world.track, car).center) - 4.0f);
    bool good = !terrain.solid(eye) && eye.y > 2.0f && std::min(rails, cars) > 4.0f;
    if (p.camera.inTunnel) {
        const models::TunnelShape shape;
        const Frame frame = world.track.frameAt(place);
        const glm::vec3 from = eye - frame.position;
        const float above = glm::dot(from, frame.up);
        good = terrain.inTunnel(place, 0.0f, 0.0f, 1.0f) == 1.0f && std::abs(glm::dot(from, frame.right)) < shape.halfWidth - 2.0f && above > 2.0f &&
               above < shape.springing && cars > 2.0f;
    }
    if (!good)
        std::fprintf(stderr, "%s at %.2f: camera at %.1f %.1f %.1f, %.1f from the rails and %.1f from the train\n", stop.title, static_cast<double>(p.tour.seconds()),
                     static_cast<double>(eye.x), static_cast<double>(eye.y), static_cast<double>(eye.z), static_cast<double>(rails), static_cast<double>(cars));
    CHECK(good);
}

// The whole tour as one watches it. Every stop has to be the same when one jumps to it.
void testWholeTour(tour::Cut cut)
{
    Program watched(cut);
    useProgram(watched);
    const std::vector<float> before = describe(watched);
    Terrain terrain(watched.world.sites);
    watched.tour.start();
    const int count = static_cast<int>(watched.tour.stops().size());
    int steps = 0;
    int inTunnel = 0; // of the steps
    for (int stop = 0; stop < count; ++stop) {
        const int length = watched.tour.steps(stop) - watched.tour.steps(stop + 1);
        for (int i = 0; i < length; ++i, ++steps) {
            watched.tour.update(kDt);
            CHECK(watched.tour.running() && watched.tour.stop() == stop && !watched.stage.muted);
            if (i % 6 == 0) {
                terrain.follow(watched.world.track);
                checkCamera(watched, terrain);
            }
            inTunnel += watched.camera.inTunnel;
            if (i != 60)
                continue;
            Program jumped(cut);
            jumped.settings = watched.settings;
            jumped.tour.start(stop);
            jumped.run(61);
            CHECK(describe(jumped) == describe(watched));
        }
        const Weather::Strike& strike = watched.world.weather.strike();
        for (const tour::Cue& cue : watched.tour.stops()[static_cast<size_t>(stop)].cues) {
            if (cue.tag == "LIGHTNING") // the thunder follows after 3.1 seconds, unless another strike takes its place
                CHECK(strike.number == 1 && strike.age > 3.1f);
        }
    }
    CHECK(!watched.stage.stones.empty());
    for (const glm::vec3& stone : watched.stage.stones)
        CHECK(terrain.height(stone.x, stone.z) < -2.0f); // into the sea, not on an island
    CHECK(steps == static_cast<int>(std::lround(watched.tour.length() / kDt)));
    watched.tour.update(kDt);
    CHECK(!watched.tour.running());
    CHECK(describe(watched) == before);
    CHECK(inTunnel > 0 && !watched.camera.inTunnel);
}

// A whirlpool has room beside the rails, and waits while the tour is held: it does not live for long.
void testWhirlpool()
{
    Program p;
    const auto& stops = p.tour.stops();
    const auto stop = std::find_if(stops.begin(), stops.end(), [](const tour::Stop& s) { return std::strcmp(s.title, "A HOLE IN THE SEA") == 0; });
    CHECK(stop != stops.end());
    p.tour.start(static_cast<int>(stop - stops.begin()));
    p.run(120);
    CHECK(p.stage.whirlpool);

    const glm::vec2 middle(p.stage.hole.x, p.stage.hole.z);
    const Terrain terrain(p.world.sites);
    for (int i = 0; i < 24; ++i) {
        const float angle = glm::radians(15.0f * static_cast<float>(i));
        const glm::vec2 rim = middle + Vortex::kRadius * glm::vec2(std::cos(angle), std::sin(angle));
        CHECK(terrain.height(rim.x, rim.y) < -2.0f);
    }
    float nearest = 1e9f;
    for (float s = 0.0f; s < p.world.track.length(); s += 2.0f) {
        const glm::vec3 rail = p.world.track.frameAt(s).position;
        nearest = std::min(nearest, glm::distance(middle, glm::vec2(rail.x, rail.z)));
    }
    CHECK(nearest > Vortex::kRadius && nearest < 2.0f * Vortex::kRadius);

    p.order(Tour::Command::Hold);
    const float time = p.world.time;
    p.run(60);
    CHECK(p.tour.held() && p.world.time == time);
    p.order(Tour::Command::Hold);
    CHECK(!p.tour.held() && p.world.time > time);
}

// The hand really draws the track with the tool of the editor, and it is always the same one.
void testDrawnTrack()
{
    constexpr int kStop = 4;
    std::vector<float> first;
    for (const bool used : {false, true}) {
        Program p;
        if (used)
            useProgram(p);
        p.settings.quality = Quality::High;
        p.tour.start(kStop);
        CHECK(p.sketch.active() && p.camera.mode == CameraMode::TopDown);
        const std::vector<ControlPoint> before = p.world.track.points();
        p.run(60 * 8);
        CHECK(p.tour.stop() == kStop && p.camera.mode == CameraMode::Orbit);
        CHECK(!p.sketch.active() && p.sketch.message().empty() && !p.view.controlPoints);
        CHECK(p.world.track.points().front().position != before.front().position && p.world.track.length() > 400.0f);
        if (!used)
            first = describe(p);
        CHECK(describe(p) == first);
    }
}

void testEscape()
{
    Program p;
    useProgram(p);
    const std::vector<float> before = describe(p);
    for (int stop = 0; stop < static_cast<int>(p.tour.stops().size()); ++stop) {
        p.tour.start(stop);
        p.run(150);
        CHECK(p.tour.stop() == stop && describe(p) != before);
        p.order(Tour::Command::End);
        CHECK(!p.tour.running() && describe(p) == before);
    }
}

// What one sees, after every step.
struct Moment {
    int stop;
    float seconds;
    glm::vec3 eye;
    float train; // its place on the track
};

// Some stops in the loop of the program, on a monitor with so many pictures in a second.
std::vector<Moment> watch(double rate)
{
    constexpr int kFirst = 7;
    constexpr int kStops = 5;
    Program p(tour::Cut::Short);
    p.tour.start(kFirst);
    FramePacer pacer;
    std::vector<Moment> moments;
    while (p.tour.stop() < kFirst + kStops) {
        const FramePacer::Steps steps = pacer.next(1.0 / rate);
        for (int i = 0; i < steps.count; ++i) {
            p.tour.update(steps.dt);
            moments.push_back({p.tour.stop(), p.tour.seconds(), p.eye(), p.world.train.position()});
        }
        ImGui::NewFrame();
        p.tour.handleKeys();
        p.tour.draw(1280.0f, 720.0f);
        ImGui::EndFrame();
    }
    return moments;
}

// A faster monitor shows more pictures of the same tour, and a slow computer fewer.
void testMonitors()
{
    const std::vector<Moment> steady = watch(60.0);
    for (const double rate : {30.0, 75.0, 144.0}) {
        const std::vector<Moment> moments = watch(rate);
        const double steps = static_cast<double>(steady.size()) * std::max(rate / 60.0, 1.0);
        CHECK(std::abs(static_cast<double>(moments.size()) / steps - 1.0) < 0.02);
        size_t next = 1;
        size_t compared = 0;
        for (const Moment& m : moments) {
            while (next + 1 < steady.size() && std::tie(steady[next].stop, steady[next].seconds) < std::tie(m.stop, m.seconds))
                ++next;
            const Moment& a = steady[next - 1];
            const Moment& b = steady[next];
            if (a.stop != m.stop || b.stop != m.stop || glm::distance(a.eye, b.eye) > 3.0f || std::abs(a.train - b.train) > 3.0f)
                continue; // a cut
            const float t = (m.seconds - a.seconds) / (b.seconds - a.seconds);
            CHECK(glm::distance(m.eye, glm::mix(a.eye, b.eye, t)) < 0.3f && std::abs(m.train - glm::mix(a.train, b.train, t)) < 0.3f);
            ++compared;
        }
        CHECK(static_cast<double>(compared) > 0.95 * static_cast<double>(moments.size()));
    }
}

void press(Program& p, ImGuiKey key)
{
    for (const bool down : {true, false}) {
        ImGui::GetIO().AddKeyEvent(key, down);
        ImGui::NewFrame();
        p.tour.handleKeys();
        ImGui::EndFrame();
        p.tour.update(kDt);
    }
}

void testKeys()
{
    Program p;
    p.tour.start();
    press(p, ImGuiKey_RightArrow);
    CHECK(p.tour.stop() == 1);
    press(p, ImGuiKey_Space);
    CHECK(p.tour.stop() == 2);
    press(p, ImGuiKey_LeftArrow);
    press(p, ImGuiKey_LeftArrow);
    press(p, ImGuiKey_LeftArrow);
    CHECK(p.tour.stop() == 0 && p.tour.seconds() < 0.1f); // the first one begins again

    // The mouse moves the camera while the tour is held. Afterwards it glides back to its way.
    Program other;
    other.tour.start();
    other.run(400);
    p.run(120);
    press(p, ImGuiKey_P);
    const float at = p.tour.seconds();
    const float train = p.world.train.position();
    p.camera.rotate({160.0f, 40.0f});
    p.run(60);
    CHECK(p.tour.held() && p.tour.seconds() == at && p.world.train.position() != train);
    const CameraPose turned = p.camera.pose();
    p.run(1);
    CHECK(p.camera.pose().yaw == turned.yaw); // it stays where the mouse has left it
    press(p, ImGuiKey_P);
    CHECK(!p.tour.held() && glm::distance(p.eye(), other.eye()) > 5.0f);
    while (p.tour.seconds() < other.tour.seconds())
        p.run(1);
    CHECK(p.tour.stop() == 0 && glm::distance(p.eye(), other.eye()) < 0.1f);

    // In the fight the free camera begins where the one behind the gun is.
    Camera gun;
    gun.setOrbit({30.0f, 20.0f, 60.0f}, 2.0f, 0.3f, 25.0f);
    p.stage.gunView = gun.view(16.0f / 9.0f);
    const auto& stops = p.tour.stops();
    const auto fight = std::find_if(stops.begin(), stops.end(), [](const tour::Stop& stop) { return stop.shots.front().view == tour::View::Gun; });
    CHECK(fight != stops.end());
    p.tour.start(static_cast<int>(fight - stops.begin()));
    p.run(30);
    CHECK(p.chaseView);
    p.order(Tour::Command::Hold);
    CHECK(!p.chaseView && glm::distance(p.eye(), p.stage.gunView.eye) < 0.1f);
    p.order(Tour::Command::Hold);
    CHECK(p.chaseView);

    press(p, ImGuiKey_Escape);
    CHECK(!p.tour.running());
    p.tour.start(static_cast<int>(p.tour.stops().size()) - 1);
    press(p, ImGuiKey_RightArrow); // after the last one
    CHECK(!p.tour.running());
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280.0f, 720.0f);
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures; // so that no atlas has to be built: nothing is drawn
    io.Fonts->AddFontDefaultVector();

    {
        const Program full;
        const Program brief(tour::Cut::Short);
        testTable(full.tour.stops());
        testShortCut(brief.tour.stops());
        testTexts(full.tour.stops());
        testTexts(brief.tour.stops());
    }
    testKeys();
    testMonitors();
    testWhirlpool();
    testDrawnTrack();
    testEscape();
    testWholeTour(tour::Cut::Full);
    testWholeTour(tour::Cut::Short);
    ImGui::DestroyContext();
    return 0;
}
