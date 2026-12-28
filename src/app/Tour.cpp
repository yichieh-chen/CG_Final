#include "app/Tour.h"

#include "app/TourCaption.h"
#include "core/Assets.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr float kStep = Ticker::kTick;
constexpr float kStartTime = 60.0f; // of the world, the same at every stop

// The gauges that count what is drawn look at the last picture only six times in a second: a number has
// to stand still to be read. The first two steps of a stop may still have a picture of the one before.
constexpr int kFirstCount = 3;
constexpr int kStepsPerCount = 10;

bool countsAt(int step)
{
    return step == kFirstCount || (step > kStepsPerCount && step % kStepsPerCount == 1);
}

} // namespace

Tour::Tour(tour::Targets targets, tour::Cut cut) : m_targets(std::move(targets)), m_stops(tour::stops(m_targets.tricks, cut))
{
}

float Tour::seconds() const
{
    return kStep * current().pace * m_clock.ticks();
}

float Tour::length() const
{
    return kStep * static_cast<float>(steps());
}

int Tour::steps(int first) const
{
    int sum = 0;
    for (size_t i = static_cast<size_t>(first); i < m_stops.size(); ++i)
        sum += stepsOf(m_stops[i]);
    return sum;
}

int Tour::stepsOf(const tour::Stop& stop)
{
    return static_cast<int>(std::lround(stop.length() / kStep));
}

int Tour::countedSteps() const
{
    // There may be two steps from one picture to the next.
    const int step = m_clock.count();
    if (!running() || (!countsAt(step + 1) && !countsAt(step + 2)))
        return 0;
    const bool counted = std::any_of(current().gauges.begin(), current().gauges.end(), [](const tour::Gauge& gauge) { return gauge.counted; });
    return counted ? stepsOf(current()) - step : 0;
}

void Tour::start(int stop)
{
    tour::Targets& t = m_targets;
    const World& world = t.world;
    if (!running()) {
        Saved saved{world.track.points(), world.track.curveType(), world.train, world.flock, world.boats, world.weather, world.time,
                    t.camera, t.chaseView, t.water, t.post, t.view, t.showcase, t.headlight, t.shadows, t.parallax, t.rockRelief, {}};
        for (const PerformanceTrick& trick : t.tricks)
            saved.tricks.push_back(*trick.on);
        m_saved = std::move(saved);
    }
    m_track.clear();
    begin(std::clamp(stop, 0, static_cast<int>(m_stops.size()) - 1));
}

void Tour::end()
{
    if (!running())
        return;
    tour::Targets& t = m_targets;
    World& world = t.world;
    clearStage();
    world.track.setCurveType(m_saved->curveType);
    world.track.setPoints(m_saved->points);
    world.train = m_saved->train;
    world.flock = m_saved->flock;
    world.boats = m_saved->boats;
    world.weather = m_saved->weather;
    world.time = m_saved->time;
    t.stage.setQuality(t.settings.quality);
    t.water = m_saved->water;
    t.post = m_saved->post;
    t.view = m_saved->view;
    t.showcase = m_saved->showcase;
    t.headlight = m_saved->headlight;
    t.shadows = m_saved->shadows;
    t.parallax = m_saved->parallax;
    t.rockRelief = m_saved->rockRelief;
    for (size_t i = 0; i < t.tricks.size(); ++i)
        *t.tricks[i].on = m_saved->tricks[i];
    t.camera = m_saved->camera;
    t.chaseView = m_saved->chaseView;
    m_saved.reset();
    m_held = false;
}

void Tour::update(float dt)
{
    obey(std::exchange(m_command, Command::None));
    if (!running())
        return;
    if (!m_held && m_clock.count() >= stepsOf(current())) {
        if (m_index + 1 == static_cast<int>(m_stops.size())) {
            end();
            return;
        }
        begin(m_index + 1);
    }
    bool ticked = false;
    if (!m_held) {
        doCues();
        if (current().animate)
            current().animate(m_targets, seconds());
        ticked = m_clock.step(dt);
    }
    // A fight waits while it is held, so that one can walk around in it. Most other things go on.
    if (m_held && (current().act || current().waits))
        m_targets.camera.update(dt);
    else
        m_targets.stage.simulate(dt);
    moveCamera(dt);
    if (ticked)
        recordGauges();
}

void Tour::obey(Command command)
{
    switch (command) {
    case Command::None:
        break;
    case Command::Next:
        if (m_index + 1 < static_cast<int>(m_stops.size()))
            begin(m_index + 1);
        else
            end();
        break;
    case Command::Back:
        begin(std::max(m_index - 1, 0));
        break;
    case Command::Hold:
        hold(!m_held);
        break;
    case Command::End:
        end();
        break;
    }
}

void Tour::begin(int index)
{
    m_index = index;
    m_clock = {};
    m_cue = 0;
    m_tag.clear();
    m_tagTick = m_itemTick = 0.0f;
    m_held = false;
    m_shot = -1;
    m_offset = {};
    const tour::Stop& stop = current();
    m_item = stop.item;
    m_traces.assign(stop.gauges.size(), {});

    // What happens before the stop is skipped, so that nothing begins from rest.
    tour::Targets& t = m_targets;
    t.stage.mute(true);
    setScene(stop);
    doCues();
    moveCamera(0.0f);
    const int least = static_cast<int>(std::lround(stop.warmUp / kStep));
    const int most = static_cast<int>(std::lround(stop.warmUpLimit / kStep));
    for (int i = 0; i < least || (stop.ready && i < most && !stop.ready(t)); ++i) {
        t.stage.simulate(kStep);
        moveCamera(0.0f);
    }
    t.stage.mute(false);
}

// Takes away what a stop has put there.
void Tour::clearStage()
{
    tour::Targets& t = m_targets;
    t.stage.stopPlaying();
    t.stage.tidyUp();
    t.sketch.cancel();
    t.world.props.clear();
    t.world.dynamicMeshes.clear();
    t.world.built.clear();
    t.world.ink.clear();
    t.world.gapBegin = t.world.gapEnd = 0.0f;
}

// Everything on and at its beginning, whatever happened before.
void Tour::setScene(const tour::Stop& stop)
{
    tour::Targets& t = m_targets;
    World& world = t.world;
    clearStage();
    world.time = kStartTime;
    world.flock = Flock();
    world.boats = Boats();
    world.weather = Weather();
    world.weather.lightning = m_saved->weather.lightning; // some people cannot stand it
    world.weather.jumpTo(stop.mood);
    loadTrack(stop.track);
    world.train = Train();
    world.train.setCarCount(stop.cars);
    world.train.cruiseSpeed = stop.speed;
    world.train.usePhysics = stop.gravity;
    world.train.running = true;
    world.train.place(world.track, stop.trainAt);

    t.camera.resetOrbit();
    t.water = WaterSettings();
    t.post = PostSettings();
    t.view = WorldViewSettings();
    t.view.controlPoints = false;
    t.view.boats = stop.boats;
    t.showcase = ShowcaseSettings();
    t.headlight = t.shadows = t.parallax = t.rockRelief = true;
    for (const PerformanceTrick& trick : t.tricks)
        *trick.on = true;
    t.stage.setQuality(t.settings.quality);
    if (stop.act) {
        t.stage.playAct(*stop.act);
        world.weather.jumpTo(stop.mood);
    }
}

// A stop may change its track, but most of them leave it alone.
void Tour::loadTrack(const char* name)
{
    Track& track = m_targets.world.track;
    if (m_track == name && m_trackRevision == track.revision())
        return;
    track.setCurveType(CurveType::BSpline);
    track.load(assetPath(std::string("tracks/") + name));
    m_track = name;
    m_trackRevision = track.revision();
}

bool Tour::isDue(float at, const tour::Condition& when) const
{
    return at <= seconds() + 0.5f * kStep * current().pace && (!when || when(m_targets));
}

void Tour::doCues()
{
    const std::vector<tour::Cue>& cues = current().cues;
    for (; m_cue < cues.size() && isDue(cues[m_cue].at, cues[m_cue].when); ++m_cue) {
        const tour::Cue& cue = cues[m_cue];
        if (cue.act)
            cue.act(m_targets);
        if (!cue.tag.empty()) {
            m_tag = cue.tag;
            m_tone = cue.tone;
            m_tagTick = m_clock.ticks();
        }
        if (cue.item) {
            m_item = cue.item;
            m_itemTick = m_clock.ticks();
        }
    }
}

// Along the path, plus what the mouse has done while the tour was held. That goes back to nothing
// as soon as the tour goes on.
void Tour::moveCamera(float dt)
{
    const std::vector<tour::Shot>& shots = current().shots;
    const int last = m_shot;
    for (size_t next = static_cast<size_t>(m_shot + 1); next < shots.size() && isDue(shots[next].at, shots[next].when); ++next)
        m_shot = static_cast<int>(next);
    const tour::Shot& shot = shots[static_cast<size_t>(m_shot)];
    Camera& camera = m_targets.camera;
    if (m_shot != last) { // a cut
        m_offset = {};
        m_targets.chaseView = shot.view == tour::View::Gun;
        camera.mode = shot.view == tour::View::Top ? CameraMode::TopDown : shot.view == tour::View::Train ? CameraMode::Ride : CameraMode::Orbit;
        camera.inTunnel = shot.inTunnel;
        camera.resetRideLook();
    } else if (m_held) {
        m_offset = m_offset + (camera.pose() - m_shown);
    } else {
        constexpr float kReturn = 4.0f; // per second
        m_offset = m_offset * std::exp(-kReturn * dt);
    }
    if (shot.view == tour::View::Gun)
        return;
    camera.setPose(tour::poseAt(shot, seconds(), m_targets) + m_offset);
    m_shown = camera.pose();
}

void Tour::hold(bool on)
{
    m_held = on;
    if (current().shots[static_cast<size_t>(m_shot)].view != tour::View::Gun) {
        m_shown = m_targets.camera.pose();
        return;
    }
    // The view from behind the gun cannot be turned: the free camera takes its place.
    const PassView view = m_targets.stage.shownView();
    m_targets.chaseView = !on;
    if (!on)
        return;
    const glm::vec3 back(view.view[0].z, view.view[1].z, view.view[2].z);
    constexpr float kDistance = 40.0f;
    m_targets.camera.setOrbit(view.eye - kDistance * back, std::atan2(back.x, back.z), std::asin(glm::clamp(back.y, -1.0f, 1.0f)), kDistance);
}

void Tour::recordGauges()
{
    const int step = m_clock.count();
    if (step < kFirstCount)
        return;
    const std::vector<tour::Gauge>& gauges = current().gauges;
    for (size_t i = 0; i < gauges.size(); ++i) {
        std::vector<float>& trace = m_traces[i];
        trace.resize(static_cast<size_t>(step), !gauges[i].counted || countsAt(step) ? gauges[i].value(m_targets) : trace.back());
    }
}

void Tour::handleKeys()
{
    const auto pressed = [](ImGuiKey key) { return ImGui::IsKeyPressed(key, false); };
    if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_Space))
        order(Command::Next);
    if (pressed(ImGuiKey_LeftArrow))
        order(Command::Back);
    if (pressed(ImGuiKey_P))
        order(Command::Hold);
    if (pressed(ImGuiKey_Escape))
        order(Command::End);
}

void Tour::draw(float width, float height) const
{
    tour::Caption caption;
    caption.stop = &current();
    caption.number = m_index + 1;
    caption.count = static_cast<int>(m_stops.size());
    caption.seconds = seconds();
    caption.item = m_item;
    caption.itemAge = kStep * (m_clock.ticks() - m_itemTick);
    caption.tag = m_tag;
    caption.tone = m_tone;
    caption.tagAge = kStep * (m_clock.ticks() - m_tagTick);
    caption.traces = &m_traces;
    caption.held = m_held;
    caption.keys = m_held || (m_index == 0 && showKeys);
    caption.gunView = m_targets.chaseView;
    caption.view = m_targets.stage.shownView();
    if (current().marks)
        caption.marks = current().marks(m_targets, seconds());
    tour::drawCaption(caption, width, height);
}
