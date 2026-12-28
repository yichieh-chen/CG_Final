#include "world/Stickers.h"

#include "core/Models.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <tuple>

namespace stickers {

namespace {

constexpr size_t kMostStickers = 200; // in a file
constexpr float kInFront = 0.5f; // how far a sticker reaches over what stands out, for example window frames

// How far it follows a surface that bends away. The boiler is round and has nothing visible inside; the passenger
// cars are open, and the picture must not show up again on the seats behind the wall.
float reachBehind(const Sticker& s) { return s.body == 0 ? std::max(0.6f * s.size, 0.5f) : 0.5f; }

using Polygon = std::vector<Vertex>;

// Keeps the side where value(position) >= 0.
template <class Value> void clip(Polygon& polygon, const Value& value)
{
    Polygon kept;
    for (size_t i = 0; i < polygon.size(); ++i) {
        const Vertex& a = polygon[i];
        const Vertex& b = polygon[(i + 1) % polygon.size()];
        const float va = value(a.position), vb = value(b.position);
        if (va >= 0.0f)
            kept.push_back(a);
        if ((va >= 0.0f) != (vb >= 0.0f)) {
            const float t = va / (va - vb);
            Vertex cut = a;
            cut.position = glm::mix(a.position, b.position, t);
            cut.normal = glm::mix(a.normal, b.normal, t);
            kept.push_back(cut);
        }
    }
    polygon = std::move(kept);
}

glm::vec3 safeNormal(const glm::vec3& v, const glm::vec3& otherwise)
{
    const float length = glm::length(v);
    return length > 1e-5f ? v / length : otherwise;
}

} // namespace

int bodyOfCar(int car, int carCount)
{
    return car > 0 && car == carCount - 1 ? kCaboose : car;
}

std::optional<int> carOfBody(int body, int carCount)
{
    if (body == 0)
        return 0;
    if (body == kCaboose)
        return carCount > 1 ? std::optional<int>(carCount - 1) : std::nullopt;
    return body > 0 && body < carCount - 1 ? std::optional<int>(body) : std::nullopt;
}

const MeshData& carBody(int body)
{
    static const std::array<MeshData, 3> bodies{{models::locomotive(), models::passengerCar(glm::vec3(1.0f)), models::caboose()}};
    return bodies[body == 0 ? 0 : body == kCaboose ? 2 : 1];
}

std::optional<Hit> hitSurface(const MeshData& mesh, const Ray& ray)
{
    std::optional<Hit> best;
    float nearest = std::numeric_limits<float>::max();
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const Vertex& a = mesh.vertices[mesh.indices[i]];
        const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        // Moeller and Trumbore
        const glm::vec3 ab = b.position - a.position, ac = c.position - a.position;
        const glm::vec3 p = glm::cross(ray.direction, ac);
        const float det = glm::dot(ab, p);
        if (det <= 1e-9f) // from behind, or along the face
            continue;
        const glm::vec3 t = ray.origin - a.position;
        const float u = glm::dot(t, p) / det;
        if (u < 0.0f || u > 1.0f)
            continue;
        const glm::vec3 q = glm::cross(t, ab);
        const float v = glm::dot(ray.direction, q) / det;
        if (v < 0.0f || u + v > 1.0f)
            continue;
        const float distance = glm::dot(ac, q) / det;
        if (distance <= 0.0f || distance >= nearest)
            continue;
        nearest = distance;
        const glm::vec3 normal = safeNormal((1.0f - u - v) * a.normal + u * b.normal + v * c.normal, glm::normalize(glm::cross(ab, ac)));
        best = Hit{distance, ray.at(distance), normal};
    }
    return best;
}

glm::vec3 meanNormal(const MeshData& mesh, const Ray& ray, const Hit& hit, float size)
{
    const glm::vec3 side = glm::normalize(glm::cross(ray.direction, std::abs(ray.direction.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
    const glm::vec3 above = glm::cross(side, ray.direction);
    glm::vec3 sum = hit.normal;
    constexpr int kAround = 8;
    for (int i = 0; i < kAround; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / kAround;
        const Ray beside{ray.origin + 0.3f * size * (std::cos(a) * side + std::sin(a) * above), ray.direction};
        const std::optional<Hit> other = hitSurface(mesh, beside);
        if (other && std::abs(other->distance - hit.distance) < 0.6f * size && glm::dot(other->normal, hit.normal) > 0.0f)
            sum += other->normal;
    }
    return safeNormal(sum, hit.normal);
}

MeshData cutOut(const MeshData& body, const Sticker& s)
{
    const glm::vec3 right = s.right();
    const float half = 0.5f * s.size;
    const float behind = reachBehind(s);
    MeshData mesh;
    for (size_t i = 0; i + 2 < body.indices.size(); i += 3) {
        Polygon polygon{body.vertices[body.indices[i]], body.vertices[body.indices[i + 1]], body.vertices[body.indices[i + 2]]};
        // Most triangles lie completely on the wrong side of one plane.
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const Vertex& v : polygon) {
            const glm::vec3 d = v.position - s.position;
            const glm::vec3 q(glm::dot(d, right), glm::dot(d, s.up), glm::dot(d, s.normal));
            lo = glm::min(lo, q);
            hi = glm::max(hi, q);
        }
        if (lo.x > half || hi.x < -half || lo.y > half || hi.y < -half || lo.z > kInFront || hi.z < -behind)
            continue;
        const glm::vec3 face = glm::cross(polygon[1].position - polygon[0].position, polygon[2].position - polygon[0].position);
        if (glm::dot(face, s.normal) <= 0.15f * glm::length(face)) // seen from the edge the picture would only be streaks
            continue;
        for (const auto& [axis, below, over] : {std::tuple(right, half, half), std::tuple(s.up, half, half), std::tuple(s.normal, behind, kInFront)}) {
            clip(polygon, [&, axis = axis, below = below](const glm::vec3& p) { return glm::dot(p - s.position, axis) + below; });
            clip(polygon, [&, axis = axis, over = over](const glm::vec3& p) { return over - glm::dot(p - s.position, axis); });
        }
        if (polygon.size() < 3)
            continue;
        const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
        for (Vertex& v : polygon) {
            const glm::vec3 d = v.position - s.position;
            v.uv = glm::vec2(glm::dot(d, right), glm::dot(d, s.up)) / s.size + 0.5f;
            v.normal = safeNormal(v.normal, s.normal);
            v.color = glm::vec3(1.0f);
            mesh.vertices.push_back(v);
        }
        for (std::uint32_t k = 2; k < polygon.size(); ++k)
            mesh.indices.insert(mesh.indices.end(), {first, first + k - 1, first + k});
    }
    return mesh;
}

std::optional<glm::vec2> placeIn(const Sticker& s, const glm::vec3& point)
{
    const glm::vec3 d = point - s.position;
    const float height = glm::dot(d, s.normal);
    const glm::vec2 uv = glm::vec2(glm::dot(d, s.right()), glm::dot(d, s.up)) / s.size + 0.5f;
    if (height > kInFront || height < -reachBehind(s) || uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f)
        return std::nullopt;
    return uv;
}

bool save(const std::vector<Sticker>& all, const std::string& path)
{
    std::ofstream file(std::filesystem::u8path(path));
    file.precision(9);
    for (const Sticker& s : all) {
        file << s.body;
        for (const glm::vec3& v : {s.position, s.normal, s.up})
            file << ' ' << v.x << ' ' << v.y << ' ' << v.z;
        file << ' ' << s.size << ' ' << s.picture << '\n'; // the name comes last: it may contain spaces
    }
    file.close();
    return static_cast<bool>(file);
}

std::vector<Sticker> load(const std::string& path)
{
    std::vector<Sticker> all;
    std::ifstream file(std::filesystem::u8path(path));
    std::string line;
    while (all.size() < kMostStickers && std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::istringstream words(line);
        Sticker s;
        words >> s.body;
        for (glm::vec3* v : {&s.position, &s.normal, &s.up})
            words >> v->x >> v->y >> v->z;
        words >> s.size >> std::ws;
        if (!std::getline(words, s.picture) || s.picture.empty() || s.body < kCaboose)
            continue;
        const float all4 = glm::dot(s.position, s.position) + glm::dot(s.normal, s.normal) + glm::dot(s.up, s.up) + s.size;
        const glm::vec3 up = s.up - glm::dot(s.up, s.normal) / std::max(glm::dot(s.normal, s.normal), 1e-6f) * s.normal;
        if (!std::isfinite(all4) || glm::length(s.normal) < 0.1f || glm::length(up) < 0.1f || glm::length(s.position) > 50.0f)
            continue;
        s.normal = glm::normalize(s.normal);
        s.up = glm::normalize(up);
        s.size = std::clamp(s.size, Sticker::kSmallest, Sticker::kLargest);
        all.push_back(s);
    }
    return all;
}

} // namespace stickers
