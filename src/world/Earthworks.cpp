#include "world/Earthworks.h"

#include "core/Noise.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kSpacing = 1.5f;

// Tunnels.
constexpr float kLeastCover = 4.5f;  // of natural ground above the rails to stay inside the hill
constexpr float kLeastHill = 6.0f;   // somewhere above it, or the track gets a cutting instead
constexpr float kReachOut = 4.5f;    // a tunnel ends this far outside of the thick part
constexpr float kLongestDip = 18.0f; // of thin cover between two parts of one tunnel
constexpr float kShortest = 15.0f;
constexpr float kLeastOpen = 26.0f;  // between two tunnels
constexpr float kSharpest = 0.15f;   // turn per unit
constexpr float kSteepest = 0.45f;   // vertical part of the direction
constexpr float kLeastUp = 0.80f;
constexpr size_t kMostTunnels = 12;  // of an island; their portals have to fit into the bits of a zone

// Hills over tunnels.
constexpr float kBelowCoping = 0.35f;
constexpr float kHump = 2.5f;
constexpr float kStepHeight = 4.6f;
constexpr float kInfluence = 34.0f;

// Cuttings.
constexpr float kBedHalf = 7.0f;
constexpr float kBedHalfAtPortal = 8.9f;
constexpr float kApproach = 30.0f; // arc length in front of a portal that belongs to it
constexpr float kFaceHalf = 16.0f;
constexpr float kDeepest = 7.0f;   // the sides reach this far out, where they are higher than any hill
constexpr float kFar = 1e6f;

glm::vec2 planar(const glm::vec3& p)
{
    return {p.x, p.z};
}

// The side of a cutting, x units away from its bed: steep, and steeper further out.
float cuttingSide(float x)
{
    return x > 0.0f ? 2.2f * x + 0.35f * x * x : 0.0f;
}

// The higher one of two heights, rounded where they are close.
float smoothMax(float a, float b, float width)
{
    const float h = std::max(width - std::abs(a - b), 0.0f) / width;
    return std::max(a, b) + 0.25f * width * h * h;
}

// Slopes become steps like those of the islands: flat grass and steep rock.
float stepped(float fall)
{
    const float steps = fall / kStepHeight;
    const float whole = std::floor(steps);
    return kStepHeight * (whole + glm::mix(steps - whole, glm::smoothstep(0.35f, 0.75f, steps - whole), 0.85f));
}

} // namespace

TrackSamples::TrackSamples(const Track& track)
{
    if (!(track.length() > 0.0f))
        return;
    const int count = std::max(8, static_cast<int>(std::ceil(track.length() / kSpacing)));
    spacing = track.length() / static_cast<float>(count);
    for (int i = 0; i < count; ++i)
        frames.push_back(track.frameAt(spacing * static_cast<float>(i)));
}

glm::mat4 tunnelSection(const Frame& frame)
{
    const float level = std::max(glm::length(planar(frame.tangent)), 0.1f);
    const glm::vec3 along = glm::normalize(glm::vec3(frame.tangent.x, 0.0f, frame.tangent.z));
    const glm::vec3 right = glm::normalize(frame.right - glm::dot(frame.right, along) * along);
    const glm::vec3 up = glm::cross(along, right) / level;
    return glm::mat4(glm::vec4(right, 0.0f), glm::vec4(up, 0.0f), glm::vec4(along, 0.0f), glm::vec4(frame.position, 1.0f));
}

glm::mat4 Earthworks::Portal::matrix() const
{
    return glm::mat4(glm::vec4(right.x, 0.0f, right.y, 0.0f), glm::vec4(0.0f, stretch, 0.0f, 0.0f),
                     glm::vec4(out.x, 0.0f, out.y, 0.0f), glm::vec4(position, 1.0f));
}

Earthworks::Earthworks(const TrackSamples& track, const models::Island& island, const glm::vec3& origin)
    : m_natural(island.height), m_reach(island.reach), m_spacing(track.spacing)
{
    readTrack(track, origin);
    if (std::none_of(m_samples.begin(), m_samples.end(), [](const Sample& s) { return s.nearby; })) {
        m_samples.clear();
        return;
    }
    findTunnels();
    collectStretches();
}

void Earthworks::readTrack(const TrackSamples& track, const glm::vec3& origin)
{
    const size_t count = track.frames.size();
    m_samples.resize(count);
    m_frames = track.frames;
    for (Frame& frame : m_frames)
        frame.position -= origin;
    for (size_t i = 0; i < count; ++i) {
        const Frame& frame = m_frames[i];
        Sample& s = m_samples[i];
        s.position = frame.position;
        s.nearby = glm::length(planar(s.position)) < m_reach + kInfluence;
        if (!s.nearby)
            continue;
        const float level = glm::length(planar(frame.tangent));
        s.heading = level > 1e-3f ? planar(frame.tangent) / level : glm::vec2(0.0f, 1.0f);
        s.regular = frame.up.y > kLeastUp && std::abs(frame.tangent.y) < kSteepest;
        // A corner is no place for a tunnel either.
        const glm::vec3& ahead = m_frames[next(i)].tangent;
        s.regular = s.regular && glm::dot(frame.tangent, ahead) > std::cos(kSharpest * m_spacing);

        // The bed lies below the lowest corner of the space that the train needs and is as wide as that space.
        s.bed = s.position.y + m_shape.floor - 6.0f * std::abs(frame.right.y);
        s.half = kBedHalf;
        if (frame.up.y < kLeastUp) {
            for (const float x : {-4.5f, 4.5f}) {
                for (const float y : {m_shape.floor, m_shape.crown()}) {
                    const glm::vec3 corner = x * frame.right + y * frame.up;
                    s.bed = std::min(s.bed, s.position.y + corner.y);
                    s.half = std::max(s.half, glm::length(planar(corner)) + 1.0f);
                }
            }
        }
        s.cover = m_natural(s.position.x, s.position.z) - s.position.y;
        const glm::vec2 side(-s.heading.y, s.heading.x);
        for (int k = -4; k <= 4; ++k) {
            const glm::vec2 p = planar(s.position) + side * (3.0f * static_cast<float>(k));
            s.buried = s.buried || m_natural(p.x, p.y) > s.bed - 1.0f + cuttingSide(std::abs(3.0f * static_cast<float>(k)) - s.half);
        }
    }
}

bool Earthworks::blocked(size_t sample) const
{
    constexpr float kReach = 22.0f;
    constexpr float kOwn = 24.0f; // arc length either side that belongs to the tunnel itself
    const Sample& s = m_samples[sample];
    const auto count = static_cast<float>(m_samples.size());
    for (size_t i = 0; i < m_samples.size(); ++i) {
        const Sample& other = m_samples[i];
        const glm::vec2 d = planar(other.position) - planar(s.position);
        const float gap = std::abs(static_cast<float>(i) - static_cast<float>(sample));
        if (!other.nearby || glm::dot(d, d) > kReach * kReach || std::min(gap, count - gap) * m_spacing < kOwn)
            continue;
        // Its cutting must leave the vault covered. Far below, it runs through a tunnel of its own.
        const float above = other.bed - s.position.y;
        const float beside = glm::length(d) - other.half - m_shape.halfWidth - 1.0f;
        if (above + cuttingSide(beside) < m_shape.crown() + 1.5f && above > -m_shape.parapet - kHump - 2.0f)
            return true;
    }
    return false;
}

void Earthworks::findTunnels()
{
    const size_t count = m_samples.size();
    const auto steps = [&](float length) { return static_cast<int>(std::lround(length / m_spacing)); };
    // 2 = thick cover, 1 = a tunnel may pass, 0 = not here.
    std::vector<char> kind(count, 0);
    for (size_t i = 0; i < count; ++i) {
        const Sample& s = m_samples[i];
        if (s.nearby && s.regular && s.cover > 0.5f && !blocked(i))
            kind[i] = s.cover > kLeastCover ? 2 : 1;
    }
    if (std::find(kind.begin(), kind.end(), 0) == kind.end()) // a track that never sees the sky: leave a gap, so that there is a way in
        std::fill_n(kind.begin(), std::min<size_t>(count, 12), 0);
    const auto start = static_cast<size_t>(std::find(kind.begin(), kind.end(), 0) - kind.begin());

    size_t first = 0; // of the first tunnel
    size_t free = 0;  // from here on, the next one may begin
    for (size_t k = 1; k < count && m_tunnels.size() < kMostTunnels; ++k) {
        if (kind[(start + k) % count] != 2)
            continue;
        // From the first thick part to the last one before the cover is thin for too long.
        size_t last = k;
        float highest = 0.0f;
        int dip = 0;
        size_t end = k;
        for (; end < count && kind[(start + end) % count] != 0 && dip <= steps(kLongestDip); ++end) {
            const size_t i = (start + end) % count;
            dip = kind[i] == 2 ? 0 : dip + 1;
            if (kind[i] == 2)
                last = end;
            highest = std::max(highest, m_samples[i].cover);
        }
        size_t from = k, to = last;
        for (int n = 0; n < steps(kReachOut) && kind[(start + from - 1) % count] != 0; ++n)
            --from;
        for (int n = 0; n < steps(kReachOut) && to + 1 < count && kind[(start + to + 1) % count] != 0; ++n)
            ++to;
        k = std::max(end, to + 1);
        const auto open = static_cast<size_t>(steps(kLeastOpen));
        from = std::max(from, free);
        to = std::min(to, count + (m_tunnels.empty() ? from : first) - open);
        if (highest < kLeastHill || to < from || static_cast<float>(to - from) * m_spacing < kShortest)
            continue;
        if (m_tunnels.empty())
            first = from;
        free = to + open;
        Tunnel tunnel;
        tunnel.first = (start + from) % count;
        tunnel.count = to - from + 1;
        m_tunnels.push_back(tunnel);
        addPortal(tunnel.first, true);
        addPortal((start + to) % count, false);
    }

    for (size_t t = 0; t < m_tunnels.size(); ++t) {
        const Tunnel& tunnel = m_tunnels[t];
        for (size_t n = 0; n < tunnel.count; ++n) {
            Sample& s = m_samples[(tunnel.first + n) % count];
            s.tunnel = n + 1 < tunnel.count;
            const float inside = static_cast<float>(std::min(n, tunnel.count - 1 - n)) * m_spacing;
            const float stretch = 1.0f / glm::length(planar(m_frames[(tunnel.first + n) % count].tangent));
            s.top = s.position.y + (m_shape.parapet - kBelowCoping) * stretch + kHump * glm::smoothstep(0.0f, 12.0f, inside);
        }
        // The open track that leads to the portals, with a wider bed near them.
        for (const size_t end : {size_t(0), size_t(1)}) {
            const size_t from = end == 0 ? tunnel.first : tunnel.first + tunnel.count - 1;
            const auto length = static_cast<size_t>(steps(kApproach));
            for (size_t n = 0; n <= std::min(length, count / 2); ++n) {
                Sample& s = m_samples[(from + (end == 0 ? count - n : n)) % count];
                if (n > 0 && s.tunnel)
                    break;
                s.half = std::max(s.half, glm::mix(kBedHalfAtPortal, kBedHalf, glm::smoothstep(2.0f, 14.0f, static_cast<float>(n) * m_spacing)));
                s.buried = true;
                if (end == 1 || n > 0) // the stretch from this sample to the next is open
                    s.portal = static_cast<int>(2 * t + end);
            }
        }
    }
}

void Earthworks::addPortal(size_t sample, bool atBegin)
{
    const glm::mat4 section = tunnelSection(m_frames[sample]);
    const float direction = atBegin ? -1.0f : 1.0f;
    Portal portal;
    portal.position = m_frames[sample].position;
    portal.out = direction * m_samples[sample].heading;
    portal.right = {portal.out.y, -portal.out.x};
    portal.stretch = glm::length(glm::vec3(section[1]));
    // Of the arch around the outward direction.
    portal.roll = std::asin(glm::clamp(direction * section[0].y, -1.0f, 1.0f));
    m_tunnels.back().portals[atBegin ? 0 : 1] = portal;
    const glm::vec2 center = planar(portal.position);
    m_faces.push_back({center - kFaceHalf * portal.right, center + kFaceHalf * portal.right});
}

void Earthworks::collectStretches()
{
    const auto stretch = [&](size_t i, float Sample::*level) {
        const Sample& a = m_samples[i];
        const Sample& b = m_samples[next(i)];
        Stretch s;
        s.first = i;
        s.from = planar(a.position);
        s.along = planar(b.position) - s.from;
        const float length2 = glm::dot(s.along, s.along);
        s.perLength2 = length2 > 1e-8f ? 1.0f / length2 : 0.0f;
        s.level = {a.*level, b.*level};
        s.half = {a.half, b.half};
        s.buried = a.buried || b.buried;
        if (a.portal >= 0 && !isBehind(static_cast<size_t>(a.portal), s.from + 0.5f * s.along))
            s.hidden = 1u << a.portal;
        return s;
    };
    m_vaults.resize(m_tunnels.size());
    for (size_t t = 0; t < m_tunnels.size(); ++t) {
        for (size_t n = 0; n + 1 < m_tunnels[t].count; ++n)
            m_vaults[t].push_back(stretch((m_tunnels[t].first + n) % m_samples.size(), &Sample::top));
    }

    const float half = m_reach + kCell;
    m_cells = static_cast<int>(std::ceil(2.0f * half / kCell));
    m_open.assign(static_cast<size_t>(m_cells * m_cells), {});
    for (size_t i = 0; i < m_samples.size(); ++i) {
        const Sample& a = m_samples[i];
        const Sample& b = m_samples[next(i)];
        if (!a.nearby || !b.nearby || a.tunnel)
            continue;
        const Stretch s = stretch(i, &Sample::bed);
        const float reach = std::max(a.half, b.half) + kDeepest;
        const glm::vec2 end = s.from + s.along;
        const glm::ivec2 lo = glm::max(glm::ivec2(glm::floor((glm::min(s.from, end) - reach + half) / kCell)), 0);
        const glm::ivec2 hi = glm::min(glm::ivec2(glm::floor((glm::max(s.from, end) + reach + half) / kCell)), m_cells - 1);
        for (int z = lo.y; z <= hi.y; ++z) {
            for (int x = lo.x; x <= hi.x; ++x)
                m_open[static_cast<size_t>(z * m_cells + x)].push_back(s);
        }
    }
}

const std::vector<Earthworks::Stretch>& Earthworks::cellAt(const glm::vec2& p) const
{
    const glm::ivec2 cell(glm::floor((p + m_reach + kCell) / kCell));
    return cell.x < 0 || cell.y < 0 || cell.x >= m_cells || cell.y >= m_cells ? m_none : m_open[static_cast<size_t>(cell.y * m_cells + cell.x)];
}

std::vector<glm::mat4> Earthworks::sections(const Tunnel& tunnel) const
{
    std::vector<glm::mat4> result;
    for (size_t n = 0; n < tunnel.count; ++n)
        result.push_back(tunnelSection(m_frames[(tunnel.first + n) % m_frames.size()]));
    return result;
}

bool Earthworks::ribFits(size_t sample, models::RibSpot& spot) const
{
    constexpr float kLongestLeg = 9.0f; // below the rails
    constexpr float kBeach = 0.6f;      // above the sea
    const Sample& s = m_samples[sample];
    if (s.tunnel || !s.nearby)
        return false;
    // The roof of the train leans over them where the track goes on steeply.
    const size_t all = m_samples.size(), near = std::min(static_cast<size_t>(std::lround(m_shape.crown() / m_spacing)), all / 2);
    for (size_t k = 0; k <= 2 * near; ++k) {
        if (!m_samples[(sample + all - near + k) % all].regular)
            return false;
    }
    const float across = (m_shape.halfWidth + 0.8f) * spot.size - 1.0f;
    for (int side = 0; side < 2; ++side) {
        const float x = side == 0 ? -across : across;
        const glm::vec3 p(spot.section * glm::vec4(x, 0.0f, 0.0f, 1.0f));
        const float ground = height(planar(p));
        spot.feet[side] = (ground - p.y) / spot.section[1].y;
        if (ground < kBeach || spot.feet[side] < -kLongestLeg)
            return false;
    }
    // Another part of the track may pass close by.
    const auto count = static_cast<float>(m_samples.size());
    for (size_t i = 0; i < m_samples.size(); ++i) {
        const float gap = std::abs(static_cast<float>(i) - static_cast<float>(sample));
        const glm::vec3 d = m_samples[i].position - s.position;
        if (std::min(gap, count - gap) * m_spacing > 20.0f && glm::length(planar(d)) < 16.0f && d.y < 18.0f && d.y > -14.0f)
            return false;
    }
    return true;
}

std::vector<models::RibSpot> Earthworks::ribs(const Tunnel& tunnel) const
{
    constexpr int kOutside = 4;       // at most, on each side
    constexpr float kFirst = 2.6f;    // in front of the rock face
    constexpr float kSpacing = 4.6f;
    constexpr float kInside = 7.0f;   // apart
    const size_t count = m_samples.size();
    const auto spotAt = [&](size_t sample, float size, bool inside) {
        models::RibSpot spot;
        spot.section = tunnelSection(m_frames[sample]);
        spot.feet = glm::vec2(m_shape.floor);
        spot.size = size;
        spot.inside = inside;
        return spot;
    };
    // They grow towards the outside.
    const auto outside = [&](size_t portal, bool forwards) {
        std::vector<models::RibSpot> result;
        for (int k = 0; k < kOutside; ++k) {
            const auto steps = static_cast<size_t>(std::lround((kFirst + kSpacing * static_cast<float>(k)) / m_spacing));
            const size_t sample = (portal + (forwards ? steps : count - steps % count)) % count;
            models::RibSpot spot = spotAt(sample, 1.0f + 0.05f * static_cast<float>(k), false);
            if (!ribFits(sample, spot))
                break;
            result.push_back(spot);
        }
        return result;
    };
    std::vector<models::RibSpot> result = outside(tunnel.first, false);
    std::reverse(result.begin(), result.end());
    const float length = static_cast<float>(tunnel.count - 1) * m_spacing;
    const int inside = std::max(static_cast<int>(length / kInside) - 1, 1);
    for (int k = 1; k <= inside; ++k) {
        const auto n = static_cast<size_t>(std::lround(length * static_cast<float>(k) / static_cast<float>(inside + 1) / m_spacing));
        result.push_back(spotAt((tunnel.first + n) % count, 0.8f, true));
    }
    const std::vector<models::RibSpot> after = outside((tunnel.first + tunnel.count - 1) % count, true);
    result.insert(result.end(), after.begin(), after.end());
    return result;
}

bool Earthworks::isBehind(size_t index, const glm::vec2& p) const
{
    const Portal& at = portal(index);
    const glm::vec2 d = p - planar(at.position);
    const float out = glm::dot(d, at.out);
    return out < 0.0f && out > -kApproach && std::abs(glm::dot(d, at.right)) < 1.5f * kFaceHalf;
}

std::uint32_t Earthworks::zone(const glm::vec2& p) const
{
    std::uint32_t bits = 0;
    for (size_t i = 0; i < 2 * m_tunnels.size(); ++i)
        bits |= isBehind(i, p) ? 1u << i : 0u;
    return bits;
}

glm::vec2 Earthworks::Stretch::nearest(const glm::vec2& p) const
{
    const glm::vec2 d = p - from;
    const float t = std::min(std::max(glm::dot(d, along) * perLength2, 0.0f), 1.0f);
    const glm::vec2 off = d - t * along;
    return {t, glm::dot(off, off)};
}

glm::vec2 Earthworks::Stretch::cutting(const glm::vec2& p) const
{
    const glm::vec2 here = nearest(p);
    const float beyond = std::sqrt(here.y) - glm::mix(half.x, half.y, here.x);
    return {glm::mix(level.x, level.y, here.x) + cuttingSide(beyond), beyond};
}

// As high as the rock around the portal. Further out, the cutting in front of it goes on, or the ground would have a step.
float Earthworks::wallOf(size_t index, float x) const
{
    const Portal& at = portal(index);
    const float rock = at.position.y + at.stretch * (m_shape.wallTop(x) - kBelowCoping);
    if (std::abs(x) < kBedHalfAtPortal)
        return rock;
    const glm::vec2 p = planar(at.position) + x * at.right;
    float side = kFar;
    for (const Stretch& s : cellAt(p)) {
        if (s.hidden & 1u << index)
            side = std::min(side, s.cutting(p).x);
    }
    return std::max(rock, side);
}

models::GroundEdit::Levels Earthworks::levels(const glm::vec2& p, float natural, std::uint32_t zone) const
{
    Levels result;
    result.raised = natural;
    result.cut = kFar;
    result.bed = kFar;
    if (m_samples.empty())
        return result;

    // The hill over a tunnel is as high as the wall of its portals and falls away to all sides like it.
    for (const std::vector<Stretch>& vault : m_vaults) {
        float distance2 = kInfluence * kInfluence;
        float top = 0.0f;
        for (const Stretch& s : vault) {
            const glm::vec2 here = s.nearest(p);
            if (here.y < distance2) {
                distance2 = here.y;
                top = glm::mix(s.level.x, s.level.y, here.x);
            }
        }
        if (distance2 >= kInfluence * kInfluence)
            continue;
        const float distance = std::sqrt(distance2);
        const float away = glm::smoothstep(9.5f, 15.0f, distance); // no surprises next to the masonry
        const float ragged = away > 0.0f ? 3.0f * valueNoise(glm::vec3(p.x, 0.0f, p.y) * 0.13f, 77u) * away : 0.0f;
        const float fall = m_shape.rake * std::max(distance - m_shape.shoulder + ragged, 0.0f);
        const float hill = top - glm::mix(fall, stepped(fall), away);
        // Deep under water the island must keep its edge.
        result.raised = glm::mix(result.raised, smoothMax(result.raised, hill, 1.2f), glm::smoothstep(-16.0f, -7.0f, natural));
    }

    for (size_t i = 0; i < 2 * m_tunnels.size(); ++i) {
        const Portal& at = portal(i);
        const glm::vec2 d = p - planar(at.position);
        const float x = glm::dot(d, at.right), out = glm::dot(d, at.out);
        result.changed = result.changed || (std::abs(x) < kFaceHalf + 3.0f && std::abs(out) < 3.0f);
        if (zone & 1u << i)
            result.cut = std::min(result.cut, wallOf(i, x) - 1.5f * std::min(out, 0.0f));
    }

    for (const Stretch& s : cellAt(p)) {
        if (zone & s.hidden)
            continue;
        const glm::vec2 cutting = s.cutting(p);
        result.cut = std::min(result.cut, cutting.x);
        if (s.buried)
            result.bed = std::min(result.bed, cutting.y);
    }
    if (std::abs(result.raised - natural) < 1e-3f) // exactly, or the new part would not join the old one
        result.raised = natural;
    result.changed = result.changed || result.raised != natural || result.cut < natural + 0.3f || result.bed < 3.0f;
    return result;
}

models::GroundEdit::Levels Earthworks::levelsAt(const glm::vec2& p, std::uint32_t zone) const
{
    return levels(p, m_natural(p.x, p.y), zone);
}

float Earthworks::height(const glm::vec2& p) const
{
    const Levels l = levelsAt(p, zone(p));
    return std::min(l.raised, l.cut);
}

float Earthworks::groundAround(const Portal& at, float x, float z) const
{
    const glm::vec2 p = planar(at.position) + x * at.right + z * at.out;
    const Levels l = levelsAt(p, zone(p + (z < 0.0f ? -0.01f : 0.01f) * at.out)); // the ground may jump at z = 0
    return (std::min(l.raised, l.cut) - at.position.y) / at.stretch;
}

bool Earthworks::leavesRoom(const glm::vec2& p, float size, float top) const
{
    if (m_samples.empty())
        return true;
    const Levels here = levelsAt(p, zone(p));
    if (here.cut < here.raised + 0.5f) // on the side of a cutting
        return false;
    const float ground = std::min(here.raised, here.cut);
    for (size_t i = 0; i < 2 * m_tunnels.size(); ++i) {
        const glm::vec2 d = p - planar(portal(i).position);
        const float out = glm::dot(d, portal(i).out);
        if (std::abs(glm::dot(d, portal(i).right)) < kFaceHalf && out > -7.0f && out < 8.0f)
            return false;
    }
    for (const Stretch& stretch : cellAt(p)) {
        const Sample& s = m_samples[stretch.first];
        const glm::vec2 d = p - planar(s.position);
        const float room = 4.5f + size;
        if (glm::dot(d, d) < room * room && s.position.y + m_shape.crown() > ground && s.bed < ground + top)
            return false;
    }
    return true;
}
