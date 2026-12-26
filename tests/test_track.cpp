#include "check.h"
#include "core/Assets.h"
#include "core/Sweep.h"
#include "world/Track.h"
#include "world/TrackMesh.h"
#include "world/Train.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <utility>

namespace {

const char* const kFiles[] = {"figure8", "loop0", "reset", "spiral", "sqiggle"};
const CurveType kTypes[] = {CurveType::Linear, CurveType::Cardinal, CurveType::BSpline, CurveType::Interpolating};

std::string samplePath(const std::string& name)
{
    return assetPath("tracks/" + name + ".txt");
}

bool orthonormal(const Frame& f)
{
    const float e = 1e-3f;
    return std::abs(glm::length(f.tangent) - 1.0f) < e && std::abs(glm::length(f.up) - 1.0f) < e &&
           std::abs(glm::dot(f.tangent, f.up)) < e && glm::distance(f.right, glm::cross(f.up, f.tangent)) < e &&
           std::isfinite(glm::length(f.position));
}

// No jump of the up vector: neighbours half a unit apart differ by a small turn.
void checkSteadyFrames(const Track& track)
{
    Frame previous = track.frameAt(0.0f);
    const int steps = static_cast<int>(track.length() / 0.5f);
    for (int i = 1; i <= steps; ++i) {
        const Frame f = track.frameAt(track.length() * static_cast<float>(i) / static_cast<float>(steps));
        CHECK(orthonormal(f));
        CHECK(glm::dot(f.up, previous.up) > 0.8f);
        previous = f;
    }
}

void testContinuity()
{
    for (const char* name : kFiles) {
        Track track;
        track.load(samplePath(name));
        for (const CurveType type : {CurveType::BSpline, CurveType::Cardinal, CurveType::Interpolating}) {
            track.setCurveType(type);
            for (size_t knot = 0; knot < track.points().size(); ++knot) {
                const float u = static_cast<float>(knot);
                const float h = 1.0f / 16.0f;
                const auto p = [&](float x) { return track.frameAtParam(u + x).position; };
                CHECK(glm::distance(p(-1e-4f), p(1e-4f)) < 0.05f);
                CHECK(glm::dot(track.frameAtParam(u - 1e-3f).tangent, track.frameAtParam(u + 1e-3f).tangent) >
                      0.999f);
                if (type != CurveType::BSpline)
                    CHECK(glm::distance(p(0.0f), track.points()[knot].position) < 1e-3f); // passes through the points
                if (type == CurveType::Cardinal)
                    continue;
                // The second difference of a cubic is exact at its middle point; extrapolate it to the knot.
                const auto second = [&](float x) { return (p(x + h) - 2.0f * p(x) + p(x - h)) / (h * h); };
                const glm::vec3 left = 2.0f * second(-h) - second(-2.0f * h);
                const glm::vec3 right = 2.0f * second(h) - second(2.0f * h);
                CHECK(glm::distance(left, right) < 0.5f);
            }
        }
    }
}

void testArcLength()
{
    for (const char* name : kFiles) {
        Track track;
        track.load(samplePath(name));
        for (const CurveType type : kTypes) {
            track.setCurveType(type);
            const int steps = 1000;
            const float ds = track.length() / static_cast<float>(steps);
            for (int i = 0; i < steps; ++i) {
                const float s = ds * static_cast<float>(i);
                // Walk the step in small chords, which works around corners too.
                float walked = 0.0f;
                glm::vec3 last = track.frameAt(s).position;
                const float from = track.paramAt(s);
                float to = track.paramAt(s + ds);
                if (to < from)
                    to += static_cast<float>(track.points().size());
                for (int j = 1; j <= 64; ++j) {
                    const glm::vec3 p = track.frameAtParam(glm::mix(from, to, static_cast<float>(j) / 64.0f)).position;
                    walked += glm::distance(last, p);
                    last = p;
                }
                CHECK(std::abs(walked - ds) < 0.01f * ds);
                CHECK(std::abs(track.arcLengthAt(track.paramAt(s)) - s) < 0.01f ||
                      std::abs(track.arcLengthAt(track.paramAt(s)) - s) > track.length() - 0.01f);
            }
            CHECK(glm::distance(track.frameAt(-5.0f).position, track.frameAt(track.length() - 5.0f).position) < 0.01f);
            CHECK(glm::distance(track.frameAt(3.0f * track.length() + 7.0f).position, track.frameAt(7.0f).position) <
                  0.02f);
            const float n = static_cast<float>(track.points().size());
            CHECK(glm::distance(track.frameAtParam(-0.25f).position, track.frameAtParam(n - 0.25f).position) < 0.01f);
        }
    }
    Track square;
    square.setCurveType(CurveType::Linear);
    CHECK(std::abs(square.length() - 4.0f * std::sqrt(5000.0f)) < 0.01f);
}

void testFrames()
{
    for (const char* name : kFiles) {
        Track track;
        track.load(samplePath(name));
        track.setCurveType(CurveType::Cardinal);
        checkSteadyFrames(track);
        track.setCurveType(CurveType::BSpline);
        checkSteadyFrames(track);
        track.setCurveType(CurveType::Interpolating);
        checkSteadyFrames(track);
    }

    // The loop is flown upside down at its top, as the file asks for.
    Track loop;
    loop.load(samplePath("loop0"));
    CHECK(loop.frameAtParam(0.0f).up.y < -0.9f);
    CHECK(loop.frameAtParam(2.0f).up.y > 0.9f);

    // A vertical circle whose ups all point to the sky passes twice through "up along the track".
    std::vector<ControlPoint> circle;
    for (int i = 0; i < 12; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / 12.0f;
        circle.push_back({{0.0f, 40.0f + 30.0f * std::sin(a), 30.0f * std::cos(a)}, {0.0f, 1.0f, 0.0f}});
    }
    Track track;
    track.setPoints(circle);
    checkSteadyFrames(track);

    // Neighbours that ask for opposite directions.
    std::vector<ControlPoint> opposite = Track().points();
    opposite[1].up = {0.0f, -1.0f, 0.0f};
    track.setPoints(opposite);
    checkSteadyFrames(track);

    // Every up along a straight out-and-back track.
    for (ControlPoint& p : circle) {
        p.position = {0.0f, 5.0f, p.position.z};
        p.up = {0.0f, 0.0f, 1.0f};
    }
    track.setPoints(circle);
    for (int i = 0; i < 1200; ++i)
        CHECK(orthonormal(track.frameAtParam(static_cast<float>(i) * 0.01f)));

    // Coincident points, some or all of them.
    std::vector<ControlPoint> repeated = Track().points();
    repeated.insert(repeated.begin() + 1, 4, repeated[1]);
    const std::vector<ControlPoint> single(5, ControlPoint{{1.0f, 2.0f, 3.0f}, {0.0f, 0.0f, 0.0f}});
    for (const CurveType type : kTypes) {
        track.setCurveType(type);
        for (const std::vector<ControlPoint>& points : {repeated, single}) {
            track.setPoints(points);
            for (int i = 0; i < 800; ++i) {
                CHECK(orthonormal(track.frameAtParam(static_cast<float>(i) * 0.01f)));
                CHECK(orthonormal(track.frameAt(static_cast<float>(i) * 0.5f)));
            }
            for (const Frame& f : track.sampleAdaptive(0.02f, 10.0f, 2.5f).frames)
                CHECK(orthonormal(f));
            for (const Vertex& v : buildTrackMesh(track).rails.vertices)
                CHECK(std::isfinite(glm::length(v.position)) && std::isfinite(glm::length(v.normal)));
        }
    }
}

void testEditing()
{
    Track track;
    unsigned revision = track.revision();
    const auto changed = [&] {
        const bool result = track.revision() != revision;
        revision = track.revision();
        return result;
    };
    CHECK(track.points().size() == 4);
    CHECK(!track.removePoint(0) && !changed());

    const glm::vec3 middle = track.frameAtParam(3.5f).position;
    CHECK(track.insertAfter(3) == 4 && changed());
    CHECK(track.points().size() == 5 && glm::distance(track.points()[4].position, middle) < 1e-3f);
    CHECK(track.insertAfter(0) == 1 && changed());
    CHECK(track.removePoint(1) && changed());

    ControlPoint p = track.points()[2];
    p.position.y = 30.0f;
    p.up = {0.0f, 3.0f, 0.0f};
    const float length = track.length();
    track.setPoint(2, p);
    CHECK(changed() && track.length() > length);
    CHECK(track.points()[2].up == glm::vec3(0.0f, 1.0f, 0.0f));

    bool threw = false;
    try {
        track.setPoints(std::vector<ControlPoint>(3));
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw && !changed() && track.points().size() == 5);
    track.reset();
    CHECK(changed() && track.points().size() == 4);
}

bool same(const std::vector<ControlPoint>& a, const std::vector<ControlPoint>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const ControlPoint& p, const ControlPoint& q) {
        return p.position == q.position && glm::distance(p.up, q.up) < 1e-6f;
    });
}

void testFiles()
{
    const std::string scratch = (std::filesystem::temp_directory_path() / "seatrain_test_track.txt").string();
    const size_t counts[] = {8, 4, 4, 24, 9};
    for (size_t i = 0; i < 5; ++i) {
        Track track;
        track.load(samplePath(kFiles[i]));
        CHECK(track.points().size() == counts[i]);
        track.save(scratch);
        Track copy;
        copy.load(scratch);
        CHECK(same(track.points(), copy.points()));
    }

    const auto write = [&](const std::string& text) { std::ofstream(scratch, std::ios::binary) << text; };
    const auto rejected = [&](const std::string& path) {
        Track track;
        track.load(samplePath("figure8"));
        const std::vector<ControlPoint> before = track.points();
        const unsigned revision = track.revision();
        try {
            track.load(path);
        } catch (const std::runtime_error&) {
            return same(before, track.points()) && revision == track.revision();
        }
        return false;
    };

    write("# made by hand\r\n4 # points\r\n\r\n1 2 3\r\n4 5 6 0 0 2 # tilted\r\n-7.5\t8e1 9\r\n1 1 1");
    Track track;
    track.load(scratch);
    CHECK(track.points().size() == 4);
    CHECK(track.points()[0].up == glm::vec3(0.0f, 1.0f, 0.0f));
    CHECK(track.points()[1].up == glm::vec3(0.0f, 0.0f, 1.0f));
    CHECK(track.points()[2].position == glm::vec3(-7.5f, 80.0f, 9.0f));

    const std::string three = "0 0 0\n1 0 0\n1 0 1\n";
    for (const std::string& text :
         {std::string(), std::string("hello\n"), "3\n" + three, "-4\n" + three, "4.5\n" + three + "0 0 1\n",
          "4 4\n" + three + "0 0 1\n", "4\n" + three, "4\n" + three + "0 0\n", "4\n" + three + "0 0 1 0\n",
          "4\n" + three + "0 0 x\n", "4\n" + three + "0 0 1z\n", "4\n" + three + "0 nan 1\n",
          "4\n" + three + "0 1e30 1\n", "99999999999\n" + three + "0 0 1\n"}) {
        write(text);
        CHECK(rejected(scratch));
    }
    std::filesystem::remove(scratch);
    CHECK(rejected(scratch));

    bool threw = false;
    try {
        track.save(scratch + "/no/such/folder.txt");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

constexpr float kHalfGauge = 2.5f;

void testSampling()
{
    // The deviation of evenly spaced samples on a circle is known: that of the outer rail is the larger one.
    std::vector<ControlPoint> circle;
    for (int i = 0; i < 48; ++i) {
        const float angle = 6.2831853f * static_cast<float>(i) / 48.0f;
        circle.push_back({{40.0f * std::cos(angle), 5.0f, 40.0f * std::sin(angle)}});
    }
    Track track;
    track.setPoints(circle);
    const float radius = track.length() / 6.2831853f;
    for (const int count : {8, 20, 60}) {
        const CurveSamples even = track.sampleUniform(track.length() / static_cast<float>(count));
        CHECK(static_cast<int>(even.frames.size()) == count && even.places.size() == even.frames.size());
        const float share = 1.0f - std::cos(3.14159265f / static_cast<float>(count));
        CHECK(std::abs(track.deviation(even, 0.0f).distance / (radius * share) - 1.0f) < 0.02f);
        CHECK(std::abs(track.deviation(even, kHalfGauge).distance / ((radius + kHalfGauge) * share) - 1.0f) < 0.02f);
    }

    // A stadium: two long straights joined by tight ends.
    std::vector<ControlPoint> stadium;
    for (int i = 0; i <= 8; ++i)
        stadium.push_back({{-80.0f + 20.0f * static_cast<float>(i), 5.0f, 20.0f}});
    for (int i = 0; i <= 8; ++i)
        stadium.push_back({{80.0f - 20.0f * static_cast<float>(i), 5.0f, -20.0f}});
    track.setPoints(stadium);
    const float spacing = 12.0f;
    const CurveSamples adaptive = track.sampleAdaptive(0.02f, spacing, kHalfGauge);
    int straight = 0;
    int curved = 0;
    for (size_t i = 0; i < adaptive.frames.size(); ++i) {
        const Frame& f = adaptive.frames[i];
        CHECK(glm::distance(f.position, adaptive.frames[(i + 1) % adaptive.frames.size()].position) < 1.02f * spacing);
        CHECK(glm::distance(f.position, track.frameAt(adaptive.places[i]).position) < 1e-3f);
        straight += std::abs(f.position.x) < 40.0f;
        curved += std::abs(f.position.x) > 60.0f;
    }
    CHECK(straight >= 12 && straight <= 20); // 160 units at no more than 12 each
    CHECK(curved > 3 * straight);
    // The place of the largest deviation of even samples lies in a tight end.
    const CurveSamples even = track.sampleUniform(track.length() / static_cast<float>(adaptive.frames.size()));
    const Track::Deviation worst = track.deviation(even, kHalfGauge);
    CHECK(std::abs(track.frameAt(worst.place).position.x) > 60.0f);
    CHECK(worst.distance > 4.0f * track.deviation(adaptive, kHalfGauge).distance);
    const std::vector<Frame> uniform = track.sampleUniform(2.0f).frames;
    const float gap = track.length() / static_cast<float>(uniform.size());
    CHECK(gap <= 2.001f);
    for (size_t i = 0; i < uniform.size(); ++i) {
        const float d = glm::distance(uniform[i].position, uniform[(i + 1) % uniform.size()].position);
        CHECK(d <= gap * 1.001f && d > gap * 0.95f);
    }

    Track square;
    square.setCurveType(CurveType::Linear);
    const CurveSamples corners = square.sampleAdaptive(0.02f, 1000.0f, kHalfGauge);
    CHECK(corners.frames.size() == 12); // both ends of each side and its corner
    CHECK(square.deviation(corners, 0.0f).distance < 1e-3f);
    CHECK(square.sampleUniform(1.0f).frames.size() > 240);
}

// What the editor shows: adaptive rails and as many samples at even distances, all of them or a few.
void testSamplingComparison()
{
    for (const char* name : kFiles) {
        Track track;
        track.load(samplePath(name));
        for (const CurveType type : {CurveType::Cardinal, CurveType::BSpline, CurveType::Interpolating}) {
            track.setCurveType(type);
            float tolerance = 0.0f;
            size_t all = 0;
            for (const int fewer : {1, 3, 6}) {
                TrackMeshOptions options;
                options.fewerSamples = fewer;
                const CurveSamples rails = buildTrackMesh(track, options).railSamples;
                const size_t count = rails.frames.size();
                all = fewer == 1 ? count : all;
                CHECK(count * static_cast<size_t>(fewer) >= all && (count - 1) * static_cast<size_t>(fewer) < all);
                const CurveSamples even = track.sampleUniform(track.length() / static_cast<float>(count));
                CHECK(even.frames.size() == count);

                // Evenly spread errors grow with the square of the piece length, and are smaller than those of even pieces.
                const float error = track.deviation(rails, kHalfGauge).distance;
                tolerance = fewer == 1 ? error : tolerance;
                CHECK(error < 0.025f * static_cast<float>(fewer * fewer) && error > 0.5f * tolerance * static_cast<float>(fewer * fewer));
                CHECK(track.deviation(even, kHalfGauge).distance > 1.15f * error);
            }
        }
    }
}

// Every edge of a closed surface is used once in each direction, counting vertices by position.
bool watertight(const MeshData& mesh)
{
    std::vector<glm::vec3> points;
    std::vector<size_t> id;
    for (const Vertex& v : mesh.vertices) {
        size_t k = 0;
        while (k < points.size() && glm::distance(points[k], v.position) > 1e-4f)
            ++k;
        if (k == points.size())
            points.push_back(v.position);
        id.push_back(k);
    }
    std::vector<std::pair<size_t, size_t>> edges;
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        for (size_t j = 0; j < 3; ++j)
            edges.emplace_back(id[mesh.indices[i + j]], id[mesh.indices[i + (j + 1) % 3]]);
    }
    std::vector<std::pair<size_t, size_t>> reversed;
    for (const auto& e : edges)
        reversed.emplace_back(e.second, e.first);
    std::sort(edges.begin(), edges.end());
    std::sort(reversed.begin(), reversed.end());
    return !edges.empty() && edges == reversed;
}

bool facesMatchNormals(const MeshData& mesh)
{
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        const Vertex& a = mesh.vertices[mesh.indices[i]];
        const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        const glm::vec3 n = glm::cross(b.position - a.position, c.position - a.position);
        if (glm::length(n) > 1e-4f && glm::dot(glm::normalize(n), a.normal) < 0.0f)
            return false;
    }
    return true;
}

void testMeshes()
{
    std::vector<Frame> path(3);
    path[1].position.z = 2.0f;
    path[2].position.z = 4.0f;
    const std::vector<glm::vec2> notched = {{0, 0}, {3, 0}, {3, 3}, {2, 3}, {2, 1}, {1, 1}, {1, 3}, {0, 3}};
    const MeshData channel = sweep(notched, path, false, glm::vec3(1.0f), {1.0f, 0.8f, 0.5f});
    CHECK(watertight(channel) && facesMatchNormals(channel));
    CHECK(sweep({{0, 0}, {1, 0}}, path, false, glm::vec3(1.0f)).indices.empty());

    for (const char* name : kFiles) {
        Track track;
        track.load(samplePath(name));
        for (const CurveType type : kTypes) {
            track.setCurveType(type);
            TrackMeshOptions options;
            const TrackMesh adaptive = buildTrackMesh(track, options);
            options.adaptive = false;
            const TrackMesh uniform = buildTrackMesh(track, options);
            CHECK(!adaptive.railSamples.frames.empty() && adaptive.railSamples.frames.size() < uniform.railSamples.frames.size());
            CHECK(facesMatchNormals(adaptive.rails) && facesMatchNormals(adaptive.tie));
            CHECK(facesMatchNormals(adaptive.supports) && !adaptive.supports.indices.empty());
            const float ties = static_cast<float>(adaptive.tieInstances.size());
            CHECK(std::abs(track.length() / ties - options.tieSpacing) < 0.1f);
            for (const Vertex& v : adaptive.supports.vertices)
                CHECK(v.position.y > options.supportBaseY - 1.0f);
        }
    }
}

// The hill of the figure eight crosses over low track; nothing may stand in the way there.
void testSupportsAvoidTrack()
{
    Track track;
    track.load(samplePath("figure8"));
    const MeshData supports = buildTrackMesh(track).supports;
    for (float s = 0.0f; s < track.length(); s += 2.0f) {
        const Frame f = track.frameAt(s);
        for (const Vertex& v : supports.vertices) {
            const glm::vec3 d = v.position - f.position;
            const bool inside = std::abs(glm::dot(d, f.tangent)) < 1.0f && std::abs(glm::dot(d, f.right)) < 3.0f &&
                                glm::dot(d, f.up) > 0.0f && glm::dot(d, f.up) < 7.0f;
            CHECK(!inside);
        }
    }
}

// With as few and with many points, and the up vectors as well.
void testInterpolation()
{
    for (const int count : {4, 5, 7, 300}) {
        std::vector<ControlPoint> points;
        for (int i = 0; i < count; ++i) {
            const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(count);
            const float r = 100.0f + 20.0f * std::sin(5.0f * a);
            points.push_back({{r * std::cos(a), 30.0f + 15.0f * std::cos(3.0f * a), r * std::sin(a)},
                              {-0.4f * std::cos(a), 1.0f, -0.4f * std::sin(a)}});
        }
        Track track;
        track.setPoints(points);
        track.setCurveType(CurveType::Interpolating);
        for (int i = 0; i < count; ++i) {
            const Frame f = track.frameAtParam(static_cast<float>(i));
            const ControlPoint& p = track.points()[static_cast<size_t>(i)];
            CHECK(glm::distance(f.position, p.position) < 1e-3f);
            CHECK(glm::dot(f.up, glm::normalize(p.up - glm::dot(p.up, f.tangent) * f.tangent)) > 0.9999f);
        }
        checkSteadyFrames(track);
    }
}

// The train goes round an inserted loop with its wheels on the rails and its roof inwards.
void testInsertLoop()
{
    Track original;
    original.load(samplePath("archipelago"));
    for (const CurveType type : {CurveType::Cardinal, CurveType::BSpline, CurveType::Interpolating}) {
        original.setCurveType(type);
        for (int index = 0; index < static_cast<int>(original.points().size()); index += 3) {
            Track track = original;
            const Frame before = original.frameAtParam(static_cast<float>(index) + 0.5f);
            const int top = track.insertLoop(index);
            CHECK(top > index && track.points().size() > original.points().size() + 8);
            CHECK(track.points()[static_cast<size_t>(index)].position == original.points()[static_cast<size_t>(index)].position);
            const Frame bottom = track.frameAtParam(static_cast<float>(top) - 4.0f);
            CHECK(glm::distance(bottom.position, before.position) < 9.0f);
            CHECK(glm::dot(bottom.tangent, before.tangent) > 0.8f && bottom.up.y > 0.85f); // it keeps some slope

            const Frame highest = track.frameAtParam(static_cast<float>(top));
            CHECK(highest.up.y < -0.99f && glm::dot(highest.tangent, bottom.tangent) < -0.8f);
            CHECK(std::abs(highest.position.y - bottom.position.y - 32.0f) < 3.0f);
            const glm::vec3 center = 0.5f * (highest.position + bottom.position);
            for (float u = static_cast<float>(top) - 3.0f; u <= static_cast<float>(top) + 3.0f; u += 0.05f) {
                const Frame f = track.frameAtParam(u);
                glm::vec3 inwards = center - f.position;
                inwards -= glm::dot(inwards, bottom.right) * bottom.right;
                CHECK(glm::dot(f.up, glm::normalize(inwards)) > 0.85f);
            }
            checkSteadyFrames(track);

            Train train;
            train.running = true;
            train.place(track, track.arcLengthAt(static_cast<float>(index)));
            std::vector<glm::vec3> ups(4, glm::vec3(0.0f));
            for (int step = 0; step < 60 * 8; ++step) {
                train.update(track, 1.0f / 60.0f);
                for (int car = 0; car < 4; ++car) {
                    const TrainCarPose pose = train.carPose(track, car);
                    const glm::vec3 up(pose.body[1]);
                    glm::vec3& last = ups[static_cast<size_t>(car)];
                    CHECK(step == 0 || glm::dot(up, last) > 0.98f);
                    last = up;
                    CHECK(glm::dot(up, glm::vec3(pose.frontBogie[1])) > 0.7f && glm::dot(up, glm::vec3(pose.rearBogie[1])) > 0.7f);
                    CHECK(std::abs(glm::distance(glm::vec3(pose.frontBogie[3]), glm::vec3(pose.rearBogie[3])) - Train::kBogieSpacing) < 0.01f);
                }
            }
        }
    }

    // Straight up there is no direction in which a loop could go.
    Track loop;
    loop.load(samplePath("loop0"));
    const std::vector<ControlPoint> points = loop.points();
    CHECK(loop.insertLoop(0) == -1 && loop.points().size() == points.size());
}

// Points that a user may well produce: far too high, far apart, nearly on top of each other.
void testExtremePoints()
{
    const auto point = [](float x, float y, float z) { return ControlPoint{{x, y, z}}; };
    std::vector<ControlPoint> crowded;
    for (int i = 0; i < 12; ++i)
        crowded.push_back(point(0.4f * static_cast<float>(i % 4), 20.0f + 0.3f * static_cast<float>(i % 3), 0.5f * static_cast<float>(i)));
    std::vector<ControlPoint> vast;
    for (int i = 0; i < 200; ++i)
        vast.push_back(point(i % 2 ? 2000.0f : -2000.0f, i % 3 ? 2000.0f : 0.0f, static_cast<float>(i * 20 - 2000)));
    const std::vector<std::vector<ControlPoint>> cases = {
        {point(50, 150, 0), point(0, 150, 50), point(-50, -14, 0), point(0, 150, -50)},       // steep
        {point(50, 20, 0), point(50.1f, 20, 0), point(49.9f, 20.1f, 0.1f), point(0, 20, 40)}, // a cluster
        {point(60, 20, 0), point(-60, 20, 0.5f), point(60, 20, 1), point(-60, 20, 1.5f)},     // hairpins
        crowded, vast};
    for (const std::vector<ControlPoint>& points : cases) {
        for (const CurveType type : kTypes) {
            Track track;
            track.setPoints(points);
            track.setCurveType(type);
            for (const bool adaptive : {true, false}) {
                TrackMeshOptions options;
                options.adaptive = adaptive;
                const TrackMesh mesh = buildTrackMesh(track, options);
                CHECK(mesh.rails.vertices.size() < 3000000 && mesh.supports.vertices.size() < 3000000);
                CHECK(mesh.tieInstances.size() < 20000);
                std::vector<glm::vec3> path;
                for (float s = 0.0f; s < track.length(); s += 1.0f)
                    path.push_back(track.frameAt(s).position);
                for (const Vertex& v : mesh.supports.vertices)
                    CHECK(std::isfinite(glm::length(v.position)) && v.position.y > options.supportBaseY - 1.0f);
                const size_t skip = path.size() > 5000 ? 5000 : 1; // the vast one takes too long to check fully
                for (size_t i = 0; i < mesh.rails.vertices.size(); i += skip) {
                    float nearest = 1e9f;
                    for (const glm::vec3& p : path)
                        nearest = std::min(nearest, glm::distance(p, mesh.rails.vertices[i].position));
                    CHECK(nearest < (type == CurveType::Linear ? 9.0f : 4.5f));
                }
            }
        }
    }
    const glm::vec3 inside = Track::clampToEditArea({1.0e6f, -500.0f, -1.0e6f});
    CHECK(inside.x < 1000.0f && inside.z > -1000.0f && inside.y > -18.0f);
    CHECK(Track::clampToEditArea({12.0f, 34.0f, -56.0f}) == glm::vec3(12.0f, 34.0f, -56.0f));
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testContinuity();
    testArcLength();
    testFrames();
    testEditing();
    testFiles();
    testSampling();
    testSamplingComparison();
    testMeshes();
    testSupportsAvoidTrack();
    testInterpolation();
    testInsertLoop();
    testExtremePoints();
    return 0;
}
