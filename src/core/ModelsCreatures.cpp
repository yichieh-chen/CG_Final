#include "core/ModelKit.h"
#include "core/Models.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>

namespace models {

using namespace kit;

namespace {

// Low-poly control cage of quads: rows of points around the body, with parts
// pulled out of the surface. Column 0 lies on the front centre line and the
// columns run towards +X, so faces c and kColumns - 1 - c mirror each other.
class Cage {
public:
    static constexpr int kColumns = 12;

    struct Row {
        float y;
        float halfWidth;
        float front; // z of the front and back points
        float back;
        glm::vec3 color; // of the faces above this row
    };

    // Closes both ends with a fan around a point.
    Cage(const std::vector<Row>& rows, float bottomY, float topY)
    {
        for (const Row& row : rows)
            for (int c = 0; c < kColumns; ++c) {
                const float a = static_cast<float>(c) / kColumns * glm::two_pi<float>();
                const bool center = c % (kColumns / 2) == 0;
                m_points.emplace_back(center ? 0.0f : std::sin(a) * row.halfWidth, row.y,
                                      glm::mix(row.back, row.front, 0.5f + 0.5f * std::cos(a)));
            }
        const auto at = [](size_t r, int c) { return static_cast<int>(r) * kColumns + c % kColumns; };
        for (size_t r = 0; r + 1 < rows.size(); ++r)
            for (int c = 0; c < kColumns; ++c)
                m_faces.push_back({{at(r, c), at(r, c + 1), at(r + 1, c + 1), at(r + 1, c)}, rows[r].color});
        const auto pole = [&](size_t r, float y, bool top) {
            const int index = static_cast<int>(m_points.size());
            m_points.emplace_back(0.0f, y, 0.5f * (rows[r].front + rows[r].back));
            for (int c = 0; c < kColumns; ++c) {
                const int a = at(r, top ? c : c + 1), b = at(r, top ? c + 1 : c);
                m_faces.push_back({{a, b, index, -1}, rows[r].color});
            }
        };
        pole(0, bottomY, false);
        pole(rows.size() - 1, topY, true);
    }

    static int face(int row, int column) { return row * kColumns + (column + kColumns) % kColumns; }
    static std::vector<int> patch(int row, int firstColumn, int columns)
    {
        std::vector<int> faces;
        for (int i = 0; i < columns; ++i)
            faces.push_back(face(row, firstColumn + i));
        return faces;
    }

    void paint(const std::vector<int>& faces, const glm::vec3& color)
    {
        for (int f : faces)
            m_faces[static_cast<size_t>(f)].color = color;
    }

    // Pulls a connected patch out of the surface and walls up the gap. The patch keeps its face numbers.
    void extrude(const std::vector<int>& faces, const std::function<glm::vec3(const glm::vec3&)>& move, const glm::vec3& wallColor)
    {
        std::map<std::pair<int, int>, int> edges; // directed edge to the face it belongs to
        for (int f : faces)
            forEachEdge(m_faces[static_cast<size_t>(f)], [&](int a, int b) { edges[{a, b}] = f; });
        std::map<int, int> moved;
        for (const auto& [edge, f] : edges)
            if (moved.find(edge.first) == moved.end()) {
                moved[edge.first] = static_cast<int>(m_points.size());
                m_points.push_back(move(m_points[static_cast<size_t>(edge.first)]));
            }
        for (const auto& [edge, f] : edges)
            if (edges.find({edge.second, edge.first}) == edges.end())
                m_faces.push_back({{edge.first, edge.second, moved[edge.second], moved[edge.first]}, wallColor});
        for (int f : faces)
            for (int& p : m_faces[static_cast<size_t>(f)].points)
                if (p >= 0)
                    p = moved[p];
    }

    // The same operation on the patch and on its mirror image.
    void extrudePair(const std::vector<int>& faces, const std::function<glm::vec3(const glm::vec3&)>& move, const glm::vec3& wallColor)
    {
        extrude(faces, move, wallColor);
        const auto flip = [](glm::vec3 p) { return glm::vec3(-p.x, p.y, p.z); };
        extrude(mirrored(faces), [&](const glm::vec3& p) { return flip(move(flip(p))); }, wallColor);
    }

    static std::vector<int> mirrored(std::vector<int> faces)
    {
        for (int& f : faces)
            f = f / kColumns * kColumns + kColumns - 1 - f % kColumns;
        return faces;
    }

    void paintWhere(const std::function<bool(const glm::vec3& center, const glm::vec3& normal)>& test, const glm::vec3& color)
    {
        for (Face& face : m_faces) {
            const auto p = [&](size_t i) { return m_points[static_cast<size_t>(face.points[i])]; };
            const glm::vec3 normal = glm::normalize(glm::cross(p(1) - p(0), p(2) - p(0)));
            if (test((p(0) + p(1) + p(2)) / 3.0f, normal))
                face.color = color;
        }
    }

    void deform(const std::function<glm::vec3(const glm::vec3&)>& move)
    {
        for (glm::vec3& p : m_points)
            p = move(p);
    }

    MeshData mesh() const
    {
        MeshData mesh;
        for (const Face& face : m_faces) {
            const auto p = [&](size_t i) { return m_points[static_cast<size_t>(face.points[i])]; };
            if (face.points[3] < 0) {
                addPolygon(mesh, {p(0), p(1), p(2)}, face.color);
                continue;
            }
            // Pick the diagonal through the corner that ranks highest; the rank ignores the
            // sign of x, so the left and right halves triangulate alike.
            const auto rank = [&](size_t i) { return p(i).y + 0.37f * std::abs(p(i).x) + 0.11f * p(i).z; };
            const bool even = std::max(rank(0), rank(2)) > std::max(rank(1), rank(3));
            if (even) {
                addPolygon(mesh, {p(0), p(1), p(2)}, face.color);
                addPolygon(mesh, {p(0), p(2), p(3)}, face.color);
            } else {
                addPolygon(mesh, {p(1), p(2), p(3)}, face.color);
                addPolygon(mesh, {p(1), p(3), p(0)}, face.color);
            }
        }
        return mesh;
    }

private:
    struct Face {
        std::array<int, 4> points; // the last is -1 in a triangle
        glm::vec3 color;
    };

    template <class F> static void forEachEdge(const Face& face, const F& f)
    {
        const size_t n = face.points[3] < 0 ? 3 : 4;
        for (size_t i = 0; i < n; ++i)
            f(face.points[i], face.points[(i + 1) % n]);
    }

    std::vector<glm::vec3> m_points;
    std::vector<Face> m_faces;
};

MeshData refined(const Cage& cage, int level)
{
    MeshData mesh = cage.mesh();
    creaseNormals(mesh, 0.0f); // the cage itself is shown with flat faces
    for (int i = 0; i < level; ++i)
        mesh = loopSubdivide(mesh);
    return mesh;
}

// Point of the body seen from the given point outside, so that attached parts follow every level.
glm::vec3 onSurface(const MeshData& body, const glm::vec3& from, const glm::vec3& towards)
{
    const glm::vec3 direction = glm::normalize(towards - from);
    return from + direction * std::max(raycast(body, from, direction), 0.0f);
}

// Rotation that takes +Z to the direction and keeps +Y up.
glm::mat4 facing(const glm::vec3& position, const glm::vec3& direction)
{
    const glm::vec3 z = glm::normalize(direction);
    const glm::vec3 x = glm::normalize(glm::cross(glm::vec3(0, 1, 0), z));
    return glm::mat4(glm::vec4(x, 0.0f), glm::vec4(glm::cross(z, x), 0.0f), glm::vec4(z, 0.0f), glm::vec4(position, 1.0f));
}

// Round eye looking along +Z: ball, iris, slit pupil, glint, and a heavy upper lid tilted
// down by the frown angle towards -X (the nose, for the eye on the +X side).
MeshData eye(float radius, float frownDegrees, const glm::vec3& iris, const glm::vec3& lid)
{
    MeshData mesh;
    mesh.append(ellipsoid(glm::vec3(radius), 20, srgb(0xFFFBEA)));
    // Each disc bulges a little further than the one below it.
    const auto disc = [&](float size, float width, float lift, const glm::vec3& color) {
        MeshData part = lathe({{size, 0.0f}, {size * 0.6f, lift}, {0.0f, lift * 1.4f}}, 18, color);
        glm::mat4 squash = glm::scale(glm::mat4(1.0f), glm::vec3(width, 1.0f, 1.0f));
        const float depth = std::sqrt(std::max(radius * radius - size * size, 0.0f)) + 0.01f * radius;
        mesh.append(part, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, depth)) * squash * alongZ());
    };
    disc(0.66f * radius, 1.0f, 0.24f * radius, iris);
    disc(0.42f * radius, 0.75f, 0.17f * radius, srgb(0x1B1420));
    mesh.append(ellipsoid(glm::vec3(0.14f * radius), 8, srgb(0xFFFFFF)), place(glm::vec3(0.2f, 0.26f, 0.98f) * radius));

    // Half shell that covers the top of the ball.
    std::vector<glm::vec2> shell;
    for (int i = 0; i <= 5; ++i) {
        const float a = static_cast<float>(i) / 5.0f * glm::half_pi<float>();
        shell.emplace_back(i == 5 ? 0.0f : std::cos(a) * 1.16f * radius, std::sin(a) * 1.16f * radius);
    }
    mesh.append(lathe(shell, 20, lid), place({0.0f, 0.36f * radius, 0.0f}, {-14.0f, 0.0f, frownDegrees}));
    return mesh;
}

MeshData cone(const glm::vec3& base, const glm::vec3& tip, float radius, const glm::vec3& color)
{
    return tube({base, glm::mix(base, tip, 0.5f), tip}, {radius, radius * 0.72f, 0.0f}, 8, color);
}

} // namespace

// A round kraken peeking out of the water: bulbous head, ear fins, small horns, wide grin.
MeshData seaMonster(int level)
{
    const glm::vec3 skin = srgb(0x8E4FC4), skinDark = srgb(0x6A35A3), belly = srgb(0xF0B7D8);
    const glm::vec3 fin = srgb(0xF2709C), mouth = srgb(0x5A1238), tooth = srgb(0xFFF7E0), horn = srgb(0xFFD27A);

    //          y      width  front  back
    Cage cage({{-3.0f, 3.2f, 3.0f, -3.2f, skin},   // 0
               {-0.8f, 4.0f, 3.8f, -3.9f, skin},   // 1 chin
               {1.3f, 4.3f, 4.3f, -4.1f, skin},    // 2 mouth
               {3.0f, 4.1f, 4.0f, -4.2f, skin},    // 3 eyes
               {5.2f, 4.2f, 3.7f, -4.5f, skin},    // 4 brow
               {6.8f, 4.9f, 3.6f, -5.8f, skin},    // 5 dome
               {9.0f, 4.5f, 2.6f, -6.2f, skin},    // 6
               {10.9f, 2.6f, 0.4f, -4.8f, skin}},  // 7 crown
              -3.8f, 11.6f);
    for (int row : {0, 1})
        cage.paint(Cage::patch(row, -2, 4), belly);

    // Lips push out first, then the mouth sinks in.
    const std::vector<int> grin = Cage::patch(2, -2, 4);
    const auto toward = [](const glm::vec3& c, float sx, float sy, float dz) {
        return [=](const glm::vec3& p) { return glm::vec3(c.x + (p.x - c.x) * sx, c.y + (p.y - c.y) * sy, p.z + dz); };
    };
    cage.extrude(grin, toward({0.0f, 2.1f, 0.0f}, 0.95f, 0.8f, 0.45f), belly);
    cage.extrude(grin, toward({0.0f, 2.1f, 0.0f}, 0.9f, 0.85f, -0.3f), mouth);
    cage.extrude(grin, toward({0.0f, 2.1f, 0.0f}, 0.8f, 0.8f, -1.9f), mouth);
    cage.paint(grin, mouth);

    // Brow ridge over each eye.
    cage.extrudePair({Cage::face(4, 0), Cage::face(4, 1)}, [](const glm::vec3& p) { return p + glm::vec3(0.1f, 0.1f, 0.8f); }, skinDark);
    cage.paint({Cage::face(4, 0), Cage::face(4, 1), Cage::face(4, 10), Cage::face(4, 11)}, skinDark);

    // Ear fins: two extrusions out to a flat, raised tip.
    const std::vector<int> ear{Cage::face(4, 3)};
    cage.extrudePair(ear, [](const glm::vec3& p) { return glm::vec3(p.x + 1.6f, 6.1f + (p.y - 5.9f) * 1.5f, -0.6f + (p.z + 1.4f) * 0.5f); }, fin);
    cage.extrudePair(ear, [](const glm::vec3& p) { return glm::vec3(p.x + 2.2f, 7.7f + (p.y - 6.1f) * 1.2f, -1.6f + (p.z + 0.6f) * 0.35f); }, fin);
    cage.paint(ear, fin);
    cage.paint(Cage::mirrored(ear), fin);

    // Curl the corners of the mouth up.
    cage.deform([](const glm::vec3& p) {
        const float weight = glm::smoothstep(-0.8f, 1.0f, p.y) * (1.0f - glm::smoothstep(3.2f, 5.0f, p.y)) * glm::smoothstep(0.0f, 1.5f, p.z);
        return p + glm::vec3(0.0f, weight * (0.085f * p.x * p.x - 0.25f), 0.0f);
    });

    // A fin down the back.
    cage.extrude({Cage::face(5, 5), Cage::face(5, 6), Cage::face(6, 5), Cage::face(6, 6)},
                 [](const glm::vec3& p) { return glm::vec3(p.x * 0.2f, p.y + 1.6f, p.z - 2.4f); }, fin);
    cage.paint({Cage::face(5, 5), Cage::face(5, 6), Cage::face(6, 5), Cage::face(6, 6)}, fin);

    const MeshData body = refined(cage, level);
    MeshData mesh = body;
    const glm::vec3 eyeSpot = onSurface(body, {1.75f, 4.35f, 12.0f}, {1.75f, 4.35f, 0.0f});
    appendPair(mesh, eye(1.4f, 16.0f, srgb(0xFFC21A), skinDark), facing(eyeSpot + glm::vec3(0.0f, 0.1f, -0.45f), {0.16f, 0.02f, 1.0f}));
    // Fangs hang from the upper lip, two small teeth stand on the lower one.
    const glm::vec3 lip = onSurface(body, {1.0f, 2.95f, 12.0f}, {1.0f, 2.95f, 0.0f});
    appendPair(mesh, cone(lip + glm::vec3(0.0f, -0.05f, -0.6f), lip + glm::vec3(0.05f, -1.25f, -0.1f), 0.36f, tooth), glm::mat4(1.0f));
    const glm::vec3 low = onSurface(body, {1.9f, 1.25f, 12.0f}, {1.9f, 1.25f, 0.0f});
    appendPair(mesh, cone(low + glm::vec3(0.0f, -0.05f, -0.55f), low + glm::vec3(0.0f, 0.9f, -0.15f), 0.28f, tooth), glm::mat4(1.0f));
    // Freckles on the dome.
    for (const glm::vec3& spot : {glm::vec3(0.75f, 0.3f, 0.75f), glm::vec3(0.36f, 0.5f, 0.8f), glm::vec3(0.95f, 0.45f, 0.25f)}) {
        const glm::vec3 center(0.0f, 7.0f, -1.5f);
        const glm::vec3 p = onSurface(body, center + spot * 15.0f, center);
        appendPair(mesh, ellipsoid({0.6f * spot.z + 0.1f, 0.5f * spot.z + 0.1f, 0.14f}, 12, skinDark), facing(p, p - center));
    }
    const glm::vec3 hornSpot = onSurface(body, {2.0f, 14.0f, -0.4f}, {2.0f, 0.0f, -0.4f});
    appendPair(mesh, tube({hornSpot - glm::vec3(0.0f, 0.5f, 0.0f), hornSpot + glm::vec3(0.35f, 0.7f, 0.1f), hornSpot + glm::vec3(0.4f, 1.6f, 0.5f)},
                          {0.6f, 0.42f, 0.0f}, 10, horn), glm::mat4(1.0f));
    return mesh;
}

// The colours that the parts of the sea dragon share.
struct DragonColors {
    glm::vec3 skin = srgb(0x1F6F8B), skinDark = srgb(0x15475F), belly = srgb(0xF1D9A0), fin = srgb(0xF0643C);
    glm::vec3 mouth = srgb(0x7A1626), tongue = srgb(0xD23B52), tooth = srgb(0xFFF7E0), horn = srgb(0xF6C667);
};

// Teeth stand where vertical rays from inside the mouth meet the jaw.
struct Tooth { float x; float z; float length; };
void plantTeeth(MeshData& mesh, const MeshData& jaw, std::initializer_list<Tooth> teeth, float fromY, float side, const glm::vec3& color)
{
    const glm::vec3 up(0.0f, side, 0.0f);
    for (const Tooth& t : teeth) {
        const glm::vec3 origin(t.x, fromY, t.z);
        const float distance = raycast(jaw, origin, up);
        if (distance < 0.0f)
            continue;
        const glm::vec3 root = origin + up * (distance + 0.5f);
        appendPair(mesh, cone(root, root - up * (t.length + 0.5f) + glm::vec3(0.1f, 0.0f, 0.3f), 0.3f * t.length, color), glm::mat4(1.0f));
    }
}

// A neck rising from the water, a long upper jaw, swept horns and a crest.
MeshData bossSkull(int level)
{
    const DragonColors c;
    Cage cage({{-8.0f, 9.5f, 7.0f, -13.0f, c.skin},    // 0
               {-1.0f, 8.0f, 5.0f, -11.5f, c.skin},    // 1
               {5.5f, 6.4f, 2.5f, -10.0f, c.skin},     // 2
               {11.0f, 6.0f, 2.0f, -8.5f, c.skin},     // 3 throat
               {14.5f, 7.6f, 3.5f, -9.0f, c.mouth},    // 4 behind the lower jaw
               {17.5f, 8.8f, 4.5f, -10.0f, c.mouth},   // 5
               {21.0f, 9.4f, 8.0f, -10.5f, c.skin},    // 6 upper jaw
               {26.0f, 9.0f, 7.0f, -10.5f, c.skin},    // 7 eyes
               {31.0f, 6.4f, 2.5f, -8.5f, c.skin}},    // 8
              -10.0f, 33.0f);
    for (int row : {4, 5})
        cage.paint(Cage::patch(row, 2, 8), c.skin); // the mouth ends at the cheeks
    for (int row : {0, 1, 2, 3})
        cage.paint(Cage::patch(row, -2, 4), c.belly);

    // The jaw is pulled forward in steps.
    const std::vector<int> upper = Cage::patch(6, -2, 4);
    const auto jaw = [](float width, float centerY, float height, float lift, float z, float roundness) {
        return [=](const glm::vec3& p) {
            return glm::vec3(p.x * width, centerY + (p.y - centerY) * height + lift, z + roundness * (p.z - 5.0f));
        };
    };
    cage.extrude(upper, jaw(0.86f, 23.0f, 0.75f, -0.2f, 13.0f, 0.6f), c.skin);
    cage.extrude(upper, jaw(0.80f, 22.0f, 1.35f, 0.4f, 21.0f, 0.8f), c.skin);
    cage.paintWhere([](const glm::vec3& p, const glm::vec3& n) { return p.z > 4.0f && p.y > 18.0f && p.y < 22.5f && n.y < -0.75f; }, c.mouth);

    // Cheek fins and crest.
    const std::vector<int> cheek{Cage::face(5, 3), Cage::face(6, 3)};
    cage.extrudePair(cheek, [](const glm::vec3& p) { return glm::vec3(p.x + 3.5f, 22.0f + (p.y - 21.5f) * 1.3f, -4.0f + (p.z + 3.0f) * 0.35f); }, c.fin);
    cage.extrudePair(cheek, [](const glm::vec3& p) { return glm::vec3(p.x + 4.5f, 26.5f + (p.y - 22.0f) * 1.5f, -9.0f + (p.z + 4.0f) * 0.3f); }, c.fin);
    cage.paint(cheek, c.fin);
    cage.paint(Cage::mirrored(cheek), c.fin);
    for (int row : {1, 3, 5, 7}) {
        const std::vector<int> spine{Cage::face(row, 5), Cage::face(row, 6)};
        const float size = row == 7 ? 1.3f : 1.0f;
        cage.extrude(spine, [size](const glm::vec3& p) { return p * glm::vec3(0.35f, 1.0f, 1.0f) + glm::vec3(0.0f, 1.5f, -4.0f) * size; }, c.fin);
        cage.extrude(spine, [size](const glm::vec3& p) { return p * glm::vec3(0.4f, 1.0f, 1.0f) + glm::vec3(0.0f, 5.5f, -4.5f) * size; }, c.fin);
        cage.paint(spine, c.fin);
    }

    const MeshData body = refined(cage, level);
    MeshData mesh = body;
    plantTeeth(mesh, body, {{1.3f, 21.0f, 2.0f}, {3.5f, 19.5f, 3.4f}, {4.6f, 16.0f, 2.2f}, {5.2f, 12.5f, 2.0f}}, 17.6f, 1.0f, c.tooth);

    // Nostrils and horns.
    const glm::vec3 nose = onSurface(body, {1.7f, 40.0f, 20.0f}, {1.7f, 0.0f, 20.0f});
    appendPair(mesh, ellipsoid({0.6f, 0.35f, 0.9f}, 10, c.skinDark), place(nose, {15.0f, 20.0f, 0.0f}));
    const glm::vec3 root = onSurface(body, {4.6f, 45.0f, -4.0f}, {4.6f, 0.0f, -4.0f});
    appendPair(mesh, tube({root - glm::vec3(0.4f, 1.6f, -0.6f), root + glm::vec3(1.0f, 2.0f, -1.5f), root + glm::vec3(2.2f, 4.4f, -5.0f),
                           root + glm::vec3(2.4f, 5.6f, -9.0f), root + glm::vec3(1.6f, 7.4f, -12.5f)},
                          {2.0f, 1.7f, 1.3f, 0.8f, 0.0f}, 12, c.horn), glm::mat4(1.0f));
    return mesh;
}

MeshData bossJaw(int level)
{
    const DragonColors c;
    // The cage lies on its back: its rows run from the hinge to the chin, its front is the underside.
    Cage cage({{-3.5f, 5.6f, 3.6f, 0.2f, c.skin},    // 0 inside the cheeks
               {1.5f, 7.6f, 5.6f, -0.9f, c.skin},    // 1
               {7.0f, 6.6f, 5.4f, -0.8f, c.skin},    // 2
               {13.0f, 5.2f, 4.6f, -0.8f, c.skin},   // 3
               {18.0f, 4.2f, 4.6f, -0.9f, c.skin}},  // 4 chin
              -5.5f, 20.8f);
    for (int row : {0, 1, 2, 3})
        cage.paint(Cage::patch(row, -2, 4), c.belly);
    std::vector<int> floor;
    for (int row : {1, 2, 3})
        for (int face : Cage::patch(row, 4, 4))
            floor.push_back(face);
    cage.extrude(floor, [](const glm::vec3& p) { return glm::vec3(0.82f * p.x, p.y, p.z + 1.6f); }, c.mouth);
    cage.paint(floor, c.mouth);

    MeshData body;
    body.append(refined(cage, level), alongZ());
    MeshData mesh = body;
    plantTeeth(mesh, body, {{1.3f, 18.6f, 1.8f}, {3.3f, 16.0f, 2.6f}, {4.3f, 12.4f, 1.8f}, {5.0f, 8.6f, 1.6f}}, 8.0f, -1.0f, c.tooth);
    mesh.append(ellipsoid({2.3f, 0.8f, 6.2f}, 14, c.tongue), place({0.0f, 0.2f, 9.0f}, {-5.0f, 0.0f, 0.0f}));
    return mesh;
}

// A reptile's eye: hardly any white, a dark ring around the iris.
MeshData bossEye()
{
    const float r = kBossEyeRadius;
    MeshData mesh = ellipsoid(glm::vec3(r), 20, srgb(0xF08A18));
    // Each disc bulges a little further than the one below it.
    const auto disc = [&](float size, float lift, const glm::vec3& color) {
        const float depth = std::sqrt(r * r - size * size) + 0.01f * r;
        mesh.append(lathe({{size, 0.0f}, {0.6f * size, 0.72f * lift}, {0.0f, lift}}, 20, color), place({0.0f, 0.0f, depth}) * alongZ());
    };
    disc(0.80f * r, 0.405f * r, srgb(0x7A2408));
    disc(0.70f * r, 0.305f * r, srgb(0xFFD83A));
    return mesh;
}

// A slit that lies flat on the ball of the eye. Made wider, it becomes the round pupil of a dazed look.
MeshData bossPupil()
{
    constexpr int kSteps = 8;
    std::vector<glm::vec3> points;
    std::vector<float> radii;
    for (int i = 0; i <= kSteps; ++i) {
        const float t = 2.0f * static_cast<float>(i) / kSteps - 1.0f;
        const float angle = 0.72f * t;
        points.push_back(kBossEyeRadius * glm::vec3(0.0f, std::sin(angle), std::cos(angle)));
        radii.push_back(i == 0 || i == kSteps ? 0.0f : 0.17f * kBossEyeRadius * (1.0f - t * t));
    }
    MeshData mesh = tube(points, radii, 8, srgb(0x120A18));
    for (Vertex& v : mesh.vertices) {
        const float height = glm::length(v.position);
        v.position *= (1.04f * kBossEyeRadius + 0.15f * (height - kBossEyeRadius)) / height;
    }
    creaseNormals(mesh, 50.0f);
    return mesh;
}

// Half a shell around the ball of the eye. Its edge lies in the plane y = 0.
MeshData bossLid()
{
    const float r = kBossEyeRadius;
    constexpr int kSteps = 4;
    std::vector<glm::vec2> shell{{1.08f * r, 0.0f}, {1.21f * r, 0.0f}}; // thicker at the edge
    for (int i = 1; i <= kSteps; ++i) {
        const float a = static_cast<float>(i) / kSteps * glm::half_pi<float>();
        shell.push_back(1.16f * r * glm::vec2(i == kSteps ? 0.0f : std::cos(a), std::sin(a)));
    }
    for (int i = kSteps; i > 0; --i) {
        const float a = static_cast<float>(i) / kSteps * glm::half_pi<float>();
        shell.push_back(1.08f * r * glm::vec2(i == kSteps ? 0.0f : std::cos(a), std::sin(a)));
    }
    shell.push_back(shell.front());
    return lathe(shell, 20, DragonColors().skin);
}

// A thick ridge that ends in a spike. The nose is on its -X side.
MeshData bossBrow()
{
    return tube({{-4.2f, 1.9f, 2.6f}, {-2.6f, 2.9f, 3.0f}, {-0.2f, 3.7f, 2.7f}, {2.6f, 4.2f, 1.2f}, {5.0f, 5.0f, -1.2f}, {7.2f, 6.6f, -3.6f}},
                {0.0f, 1.05f, 1.45f, 1.35f, 0.85f, 0.0f}, 10, DragonColors().skinDark);
}

BossParts bossParts(const BossPose& pose)
{
    const glm::mat4 identity(1.0f);
    BossParts parts;
    parts.jaw = glm::rotate(glm::translate(identity, kBossHinge), pose.jaw, glm::vec3(1.0f, 0.0f, 0.0f));
    for (size_t i = 0; i < 2; ++i) {
        const glm::mat4 mirror = glm::scale(identity, glm::vec3(i == 0 ? 1.0f : -1.0f, 1.0f, 1.0f));
        const glm::mat4 socket = mirror * facing(kBossEye, kBossEyeAxis);
        glm::mat4 ball = glm::rotate(socket, pose.gaze[i].x, glm::vec3(0.0f, 1.0f, 0.0f));
        ball = glm::rotate(ball, -pose.gaze[i].y, glm::vec3(1.0f, 0.0f, 0.0f));
        parts.eyes[i] = ball;
        parts.pupils[i] = glm::scale(ball, glm::vec3(pose.pupil, 1.0f, 1.0f));
        // Turned around the axis of the eye, both lids and the brow lean towards the nose.
        const glm::mat4 leaning = glm::rotate(socket, pose.frown, glm::vec3(0.0f, 0.0f, 1.0f));
        parts.upperLids[i] = glm::rotate(leaning, -pose.upperLid, glm::vec3(1.0f, 0.0f, 0.0f));
        parts.lowerLids[i] = glm::rotate(glm::rotate(leaning, -pose.lowerLid, glm::vec3(1.0f, 0.0f, 0.0f)), glm::pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f));
        parts.brows[i] = glm::translate(leaning, glm::vec3(0.0f, pose.brow, 0.0f));
    }
    return parts;
}

// Sea dragon: all of its parts, with its mouth open and a grim look.
MeshData bossHead(int level)
{
    BossPose pose;
    pose.jaw = 0.42f;
    const BossParts parts = bossParts(pose);
    MeshData mesh = bossSkull(level);
    mesh.append(bossJaw(level), parts.jaw);
    MeshData side;
    side.append(bossEye(), parts.eyes[0]);
    side.append(bossPupil(), parts.pupils[0]);
    side.append(bossLid(), parts.upperLids[0]);
    side.append(bossLid(), parts.lowerLids[0]);
    side.append(bossBrow(), parts.brows[0]);
    appendPair(mesh, side, glm::mat4(1.0f));
    return mesh;
}

// Low walls instead of flat bands, because the player sees them from far away and hardly from above.
// They bring their own ink lines, which stay as thick as the ring allows at any distance.
MeshData targetRing()
{
    constexpr float kHeight = 0.2f;
    constexpr float kLine = 0.05f;
    const glm::vec3 white(1.0f), ink(0.02f);
    const auto band = [](float inner, float outer, float bottom, float top, const glm::vec3& color) {
        return lathe({{inner, bottom}, {outer, bottom}, {outer, top}, {inner, top}, {inner, bottom}}, 48, color);
    };
    MeshData mesh = band(0.82f, 1.0f, 0.0f, kHeight, white);
    mesh.append(band(0.82f - kLine, 1.0f + kLine, -kLine, 0.4f * kHeight, ink));
    for (int i = 0; i < 4; ++i) {
        const glm::mat4 turned = place(glm::vec3(0.0f), {0.0f, 90.0f * static_cast<float>(i), 0.0f});
        mesh.append(bevelBox({0.055f, 0.5f * kHeight, 0.27f}, 0.01f, white), turned * place({0.0f, 0.5f * kHeight, 1.0f}));
        mesh.append(bevelBox({0.055f + kLine, 0.25f * kHeight, 0.27f + kLine}, 0.01f, ink), turned * place({0.0f, 0.1f * kHeight, 1.0f}));
    }
    return mesh;
}

MeshData treasure()
{
    const glm::vec3 wood = srgb(0xA5602F), woodDark = srgb(0x7C4422), gold = srgb(0xFFC933), goldDark = srgb(0xE59A1C);
    const glm::vec3 ruby = srgb(0xE8395B), emerald = srgb(0x2FC68B);
    MeshData mesh;
    mesh.append(bevelBox({1.9f, 0.75f, 1.2f}, 0.08f, wood), place({0.0f, 0.85f, 0.0f}));
    mesh.append(bevelBox({2.0f, 0.16f, 1.3f}, 0.05f, woodDark), place({0.0f, 0.16f, 0.0f}));
    mesh.append(bevelBox({1.98f, 0.14f, 1.28f}, 0.05f, goldDark), place({0.0f, 1.55f, 0.0f}));
    for (float x : {-1.3f, 1.3f})
        mesh.append(bevelBox({0.2f, 0.72f, 1.3f}, 0.05f, goldDark), place({x, 0.85f, 0.0f}));
    mesh.append(bevelBox({0.36f, 0.42f, 0.12f}, 0.06f, gold), place({0.0f, 1.35f, 1.3f}));
    mesh.append(cylinder(0.12f, 0.12f, 0.1f, 10, woodDark), place({0.0f, 1.38f, 1.36f}) * alongZ());

    // Barrel lid, open and leaning back on its hinge.
    std::vector<glm::vec2> arc{{-1.25f, 0.0f}, {1.25f, 0.0f}}, hoop{{-1.33f, -0.02f}, {1.33f, -0.02f}};
    for (int i = 0; i <= 10; ++i) {
        const float a = static_cast<float>(i) / 10.0f * glm::pi<float>();
        arc.emplace_back(std::cos(a) * 1.25f, 0.18f + std::sin(a) * 0.85f);
        hoop.emplace_back(std::cos(a) * 1.33f, 0.18f + std::sin(a) * 0.93f);
    }
    MeshData lid;
    lid.append(prism(arc, 3.85f, wood), place(glm::vec3(0.0f), {0.0f, 90.0f, 0.0f}));
    for (float x : {-1.3f, 1.3f})
        lid.append(prism(hoop, 0.4f, goldDark), place({x, 0.0f, 0.0f}, {0.0f, 90.0f, 0.0f}));
    lid.append(bevelBox({1.98f, 0.1f, 1.33f}, 0.04f, goldDark), place(glm::vec3(0.0f)));
    mesh.append(lid, place({0.0f, 2.45f, -1.7f}, {-72.0f, 0.0f, 0.0f}));

    // Heap of gold with a few coins and gems on top.
    mesh.append(lathe({{1.0f, 0.0f}, {0.85f, 0.35f}, {0.5f, 0.7f}, {0.0f, 0.85f}}, 14, gold),
                glm::scale(place({0.0f, 1.55f, 0.0f}), glm::vec3(1.75f, 1.0f, 1.05f)));
    const std::array<glm::vec4, 7> coins{{{-1.0f, 1.98f, 0.55f, 40.0f}, {-0.35f, 2.2f, 0.6f, 60.0f}, {0.75f, 2.12f, 0.55f, 50.0f},
                                          {0.2f, 2.5f, 0.05f, 15.0f}, {-0.8f, 2.35f, -0.1f, 25.0f}, {1.15f, 1.95f, -0.1f, 30.0f},
                                          {0.35f, 1.95f, 0.95f, 65.0f}}};
    for (const glm::vec4& c : coins)
        mesh.append(cylinder(0.36f, 0.36f, 0.12f, 12, goldDark), place(glm::vec3(c), {c.w, c.x * 40.0f, c.x * -15.0f}));
    MeshData gem = lathe({{0.0f, -0.3f}, {0.3f, 0.05f}, {0.18f, 0.2f}, {0.0f, 0.2f}}, 6, ruby);
    creaseNormals(gem, 10.0f);
    mesh.append(gem, place({0.75f, 2.5f, 0.15f}, {15.0f, 0.0f, -20.0f}));
    for (Vertex& v : gem.vertices)
        v.color = emerald;
    mesh.append(gem, place({-0.45f, 2.55f, 0.2f}, {20.0f, 0.0f, 15.0f}));
    return mesh;
}

MeshData buoy()
{
    const glm::vec3 red = srgb(0xE2432F), white = srgb(0xFFF6E6), iron = srgb(0x3A4250), lamp = srgb(0xFFE066);
    MeshData mesh;
    mesh.append(lathe({{0.0f, -1.1f}, {1.0f, -0.95f}, {1.6f, -0.35f}, {1.75f, 0.15f}}, 20, red));
    mesh.append(lathe({{1.75f, 0.15f}, {1.75f, 0.6f}}, 20, white));
    mesh.append(lathe({{1.75f, 0.6f}, {1.55f, 0.95f}, {1.1f, 1.1f}, {0.0f, 1.1f}}, 20, red));
    mesh.append(lathe({{0.85f, 1.05f}, {0.62f, 2.1f}}, 16, red));
    mesh.append(lathe({{0.64f, 2.1f}, {0.5f, 2.8f}}, 16, white));
    mesh.append(lathe({{0.5f, 2.8f}, {0.38f, 3.5f}, {0.0f, 3.5f}}, 16, red));
    mesh.append(cylinder(0.55f, 0.55f, 0.16f, 16, iron), place({0.0f, 3.45f, 0.0f}));
    mesh.append(lathe({{0.36f, 3.6f}, {0.38f, 3.9f}, {0.26f, 4.2f}, {0.0f, 4.3f}}, 14, lamp));
    for (int i = 0; i < 4; ++i) {
        const float a = (static_cast<float>(i) + 0.5f) * glm::half_pi<float>();
        const glm::vec3 d(std::sin(a), 0.0f, std::cos(a));
        mesh.append(tube({d * 1.45f + glm::vec3(0, 0.8f, 0), d * 1.35f + glm::vec3(0, 1.6f, 0), d * 0.9f + glm::vec3(0, 1.75f, 0), d * 0.6f + glm::vec3(0, 1.75f, 0)},
                         {0.1f, 0.1f, 0.1f, 0.1f}, 6, iron));
    }
    return mesh;
}

MeshData bullet()
{
    MeshData mesh = lathe({{0.0f, -2.2f}, {0.12f, -1.4f}, {0.24f, 0.0f}, {0.26f, 0.8f}, {0.18f, 1.2f}, {0.0f, 1.4f}}, 10, glm::vec3(1.0f));
    MeshData turned;
    turned.append(mesh, alongZ());
    return turned;
}

} // namespace models
