#include "core/MarchingCubes.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace {

constexpr std::ptrdiff_t kMaxNodes = 4000000; // of one group; a guard against absurd input

// Corner i of a cell, and the two corners of each edge.
constexpr int kCorner[8][3] = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}};
constexpr int kEdge[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
// Corners of each face, counter-clockwise from outside the cell.
constexpr int kFace[6][4] = {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};

using CaseTable = std::array<std::vector<std::array<int, 3>>, 256>;

int edgeBetween(int a, int b)
{
    for (int e = 0; e < 12; ++e) {
        if ((kEdge[e][0] == a && kEdge[e][1] == b) || (kEdge[e][0] == b && kEdge[e][1] == a))
            return e;
    }
    return -1;
}

bool shareFace(int edgeA, int edgeB)
{
    const auto onFace = [](int edge, int face) {
        int corners = 0;
        for (const int corner : kFace[face])
            corners += corner == kEdge[edge][0] || corner == kEdge[edge][1];
        return corners == 2;
    };
    for (int face = 0; face < 6; ++face) {
        if (onFace(edgeA, face) && onFace(edgeB, face))
            return true;
    }
    return false;
}

// Cuts the polygon into triangles without a diagonal inside a cell face: the
// neighbouring cell might draw the same diagonal, and four triangles would meet there.
bool triangulate(const std::vector<int>& polygon, std::vector<std::array<int, 3>>& triangles)
{
    const size_t n = polygon.size();
    if (n == 3) {
        triangles.push_back({polygon[0], polygon[1], polygon[2]});
        return true;
    }
    for (size_t i = 0; i < n; ++i) {
        const int before = polygon[(i + n - 1) % n], after = polygon[(i + 1) % n];
        if (shareFace(before, after))
            continue;
        const size_t kept = triangles.size();
        triangles.push_back({before, polygon[i], after});
        std::vector<int> rest = polygon;
        rest.erase(rest.begin() + static_cast<std::ptrdiff_t>(i));
        if (triangulate(rest, triangles))
            return true;
        triangles.resize(kept);
    }
    return false;
}

// Derives the 256 cases instead of listing them. On every face the surface leaves a
// line that keeps the inside corners on its right, seen from outside the cell; the lines
// join into the outlines of the polygons. When a face has two inside corners across from
// each other, each gets its own line. The choice depends on that face alone, so the cell
// next to it agrees and no crack can open between them.
CaseTable buildCaseTable()
{
    CaseTable table;
    for (int inside = 0; inside < 256; ++inside) {
        const auto isInside = [inside](int corner) { return (inside >> corner & 1) != 0; };
        std::array<int, 12> next;
        next.fill(-1);
        for (const auto& face : kFace) {
            for (int i = 0; i < 4; ++i) {
                // The line starts where the walk around the face enters the inside and ends where it leaves it again.
                if (isInside(face[i]) || !isInside(face[(i + 1) % 4]))
                    continue;
                int j = (i + 1) % 4;
                while (isInside(face[(j + 1) % 4]))
                    j = (j + 1) % 4;
                next[static_cast<size_t>(edgeBetween(face[i], face[(i + 1) % 4]))] = edgeBetween(face[j], face[(j + 1) % 4]);
            }
        }
        for (int start = 0; start < 12; ++start) {
            std::vector<int> loop;
            for (int e = start; next[static_cast<size_t>(e)] >= 0;) {
                loop.push_back(e);
                const int following = next[static_cast<size_t>(e)];
                next[static_cast<size_t>(e)] = -1;
                e = following;
            }
            if (!loop.empty())
                triangulate(loop, table[static_cast<size_t>(inside)]);
        }
    }
    return table;
}

const CaseTable& caseTable()
{
    static const CaseTable table = buildCaseTable();
    return table;
}

float falloff(float distance2, float support2)
{
    const float a = 1.0f - distance2 / support2;
    return a > 0.0f ? a * a * a : 0.0f;
}

} // namespace

float metaballField(const std::vector<Metaball>& balls, const glm::vec3& p)
{
    float sum = 0.0f;
    for (const Metaball& ball : balls) {
        const glm::vec3 d = p - ball.center;
        const float support = Metaball::kSupport * ball.radius;
        sum += falloff(glm::dot(d, d), support * support);
    }
    return sum;
}

glm::vec3 metaballGradient(const std::vector<Metaball>& balls, const glm::vec3& p)
{
    glm::vec3 sum(0.0f);
    for (const Metaball& ball : balls) {
        const glm::vec3 d = p - ball.center;
        const float support = Metaball::kSupport * ball.radius;
        const float a = 1.0f - glm::dot(d, d) / (support * support);
        if (a > 0.0f)
            sum -= (6.0f * a * a / (support * support)) * d;
    }
    return sum;
}

const std::vector<std::array<int, 3>>& MarchingCubes::caseTriangles(int insideCorners)
{
    return caseTable()[static_cast<size_t>(insideCorners & 255)];
}

const MeshData& MarchingCubes::polygonise(const std::vector<Metaball>& balls, float cellSize, const glm::vec3& color)
{
    m_mesh.vertices.clear();
    m_mesh.indices.clear();
    m_stats = {};

    // Balls that can feel each other go into one group.
    std::vector<Metaball> waiting;
    for (const Metaball& ball : balls) {
        if (ball.radius > 0.0f)
            waiting.push_back(ball);
    }
    std::vector<Metaball> group;
    while (!waiting.empty() && cellSize > 0.0f) {
        group.assign(1, waiting.back());
        waiting.pop_back();
        for (size_t i = 0; i < group.size(); ++i) {
            for (size_t j = 0; j < waiting.size();) {
                const float reach = Metaball::kSupport * (group[i].radius + waiting[j].radius);
                const glm::vec3 d = group[i].center - waiting[j].center;
                if (glm::dot(d, d) < reach * reach) {
                    group.push_back(waiting[j]);
                    waiting[j] = waiting.back();
                    waiting.pop_back();
                } else {
                    ++j;
                }
            }
        }
        // Large balls look the same on a coarser grid.
        const auto smallest = std::min_element(group.begin(), group.end(), [](const Metaball& a, const Metaball& b) { return a.radius < b.radius; });
        polygoniseGroup(group, smallest->radius > 2.4f * cellSize ? 1.5f * cellSize : cellSize, color);
    }
    return m_mesh;
}

void MarchingCubes::polygoniseGroup(const std::vector<Metaball>& balls, float cellSize, const glm::vec3& color)
{
    glm::vec3 lo(std::numeric_limits<float>::max());
    glm::vec3 hi(-std::numeric_limits<float>::max());
    for (const Metaball& ball : balls) {
        lo = glm::min(lo, ball.center - Metaball::kSupport * ball.radius);
        hi = glm::max(hi, ball.center + Metaball::kSupport * ball.radius);
    }
    // One node further out on both sides, where the field is zero, so that the surface always closes.
    const glm::ivec3 first = glm::ivec3(glm::floor(lo / cellSize)) - 1;
    const glm::ivec3 count = glm::ivec3(glm::ceil(hi / cellSize)) + 2 - first;
    const std::ptrdiff_t strideY = count.x;
    const std::ptrdiff_t strideZ = strideY * count.y;
    const std::ptrdiff_t nodes = strideZ * count.z;
    if (nodes > kMaxNodes)
        return;
    if (m_nodes.size() < static_cast<size_t>(nodes))
        m_nodes.resize(static_cast<size_t>(nodes));
    const auto position = [&](const glm::ivec3& node) { return glm::vec3(first + node) * cellSize; };
    const auto index = [&](int x, int y, int z) { return static_cast<size_t>(x + strideY * y + strideZ * z); };
    // Calls visit(y, z, from x, to x) for the rows of nodes that a ball can reach.
    const auto forRows = [&](const Metaball& ball, const auto& visit) {
        const float support = Metaball::kSupport * ball.radius;
        const glm::ivec3 from = glm::max(glm::ivec3(glm::ceil((ball.center - support) / cellSize)) - first, glm::ivec3(1));
        const glm::ivec3 to = glm::min(glm::ivec3(glm::floor((ball.center + support) / cellSize)) - first, count - 2);
        for (int z = from.z; z <= to.z; ++z) {
            for (int y = from.y; y <= to.y; ++y) {
                const glm::vec3 d = position({0, y, z}) - ball.center;
                const float halfWidth2 = support * support - d.y * d.y - d.z * d.z;
                if (halfWidth2 <= 0.0f)
                    continue;
                const float halfWidth = std::sqrt(halfWidth2);
                const int fromX = std::max(static_cast<int>(std::ceil((-d.x - halfWidth) / cellSize)), from.x);
                const int toX = std::min(static_cast<int>(std::floor((-d.x + halfWidth) / cellSize)), to.x);
                if (fromX <= toX)
                    visit(y, z, fromX, toX);
            }
        }
    };

    for (const Metaball& ball : balls) {
        const float support = Metaball::kSupport * ball.radius;
        forRows(ball, [&](int y, int z, int fromX, int toX) {
            const glm::vec3 d = position({0, y, z}) - ball.center;
            const float across = d.y * d.y + d.z * d.z;
            Node* row = &m_nodes[index(0, y, z)];
            for (int x = fromX; x <= toX; ++x) {
                const float dx = d.x + cellSize * static_cast<float>(x);
                row[x].field += falloff(across + dx * dx, support * support);
            }
            m_stats.nodes += toX - fromX + 1;
        });
    }

    const auto vertexOn = [&](const glm::ivec3& cell, int edge) {
        const int* a = kCorner[kEdge[edge][0]];
        const int* b = kCorner[kEdge[edge][1]];
        const int axis = a[0] != b[0] ? 0 : a[1] != b[1] ? 1 : 2;
        const glm::ivec3 low = cell + glm::ivec3(std::min(a[0], b[0]), std::min(a[1], b[1]), std::min(a[2], b[2]));
        glm::ivec3 high = low;
        ++high[axis];
        Node& node = m_nodes[index(low.x, low.y, low.z)];
        std::uint32_t& vertex = node.vertices[static_cast<size_t>(axis)];
        if (vertex == kNoVertex) {
            const float f1 = m_nodes[index(high.x, high.y, high.z)].field;
            Vertex v;
            v.position = position(low);
            v.position[axis] += cellSize * std::clamp((Metaball::kIso - node.field) / (f1 - node.field), 0.001f, 0.999f);
            const glm::vec3 slope = -metaballGradient(balls, v.position);
            const float steepness = glm::length(slope);
            v.normal = steepness > 1e-9f ? slope / steepness : glm::vec3(0.0f, 1.0f, 0.0f);
            v.color = color;
            vertex = static_cast<std::uint32_t>(m_mesh.vertices.size());
            m_mesh.vertices.push_back(v);
        }
        return vertex;
    };

    // The surface runs between nodes that a ball reaches and their neighbours, so the cells
    // that touch such a node are enough. Balls overlap; each cell remembers that it is done.
    const CaseTable& table = caseTable();
    std::array<size_t, 8> corner{};
    for (size_t i = 0; i < corner.size(); ++i)
        corner[i] = index(kCorner[i][0], kCorner[i][1], kCorner[i][2]);
    const auto marchRow = [&](int y, int z, int fromX, int toX) {
        Node* row = &m_nodes[index(0, y, z)];
        for (int x = fromX; x <= toX; ++x) {
            Node& node = row[x];
            if (node.marched)
                continue;
            node.marched = true;
            ++m_stats.cells;
            size_t inside = 0;
            for (size_t i = 0; i < corner.size(); ++i)
                inside |= static_cast<size_t>((&node)[corner[i]].field > Metaball::kIso) << i;
            if (inside == 0 || inside == 255)
                continue;
            ++m_stats.crossed;
            for (const std::array<int, 3>& triangle : table[inside]) {
                for (const int edge : triangle)
                    m_mesh.indices.push_back(vertexOn({x, y, z}, edge));
            }
        }
    };
    for (const Metaball& ball : balls) {
        forRows(ball, [&](int y, int z, int fromX, int toX) {
            for (int dz = -1; dz <= 0; ++dz) {
                for (int dy = -1; dy <= 0; ++dy)
                    marchRow(y + dy, z + dz, fromX - 1, toX);
            }
        });
    }
    ++m_stats.groups;

    // Leave clean nodes behind for the next group.
    for (const Metaball& ball : balls) {
        forRows(ball, [&](int y, int z, int fromX, int toX) {
            for (int dz = -1; dz <= 0; ++dz) {
                for (int dy = -1; dy <= 0; ++dy)
                    std::fill_n(&m_nodes[index(fromX - 1, y + dy, z + dz)], toX - fromX + 2, Node());
            }
        });
    }
}
