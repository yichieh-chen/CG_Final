#pragma once

#include <glm/glm.hpp>

#include <cstddef>
#include <vector>

// From a line drawn by hand on the map to a loop that a train can follow, as seen from above.
// Points are (x, z).
namespace sketch {

using Line = std::vector<glm::vec2>;

constexpr float kStep = 4.0f;     // between the points of a line
constexpr float kBend = 22.0f;    // radius of the tightest bend
constexpr float kBeside = 13.0f;  // room between two stretches that run side by side
constexpr float kReach = 250.0f;  // of the map: all islands and the sea around them
constexpr float kSnap = 20.0f;    // so close to its beginning, the end of a line is joined to it

float lengthOf(const Line& line, bool closed);

// Without doubled points, at even distances and without the shaking of the hand.
Line cleaned(const Line& stroke, float reach = kReach);

// A clean line on its way to a loop.
struct Closing {
    Line drawn;       // without what only repeats it, such as a second round or the way back along a line
    Line added;       // from its end to its beginning, both included
    bool met = false; // the pen has come back to where it began
};
Closing closed(const Line& line);

// Something on the map that a loop has to go around.
struct Post {
    glm::vec2 place{0.0f};
    float radius = 0.0f;
};
// The points of a closed loop at even distances: corners are blunted, tight bends opened, and stretches
// that would run into each other side by side are moved apart. Empty when there is no room for that.
Line rounded(const Line& loop, const std::vector<Post>& posts, float reach = kReach);

// The places where a loop crosses itself: each between the point with this index and the next one.
struct Cross {
    size_t first = 0;
    size_t second = 0;
};
std::vector<Cross> crossings(const Line& loop);
// Cuts off the parts between two passes of a crossing that are shorter than this, the shortest first.
Line withoutCurls(Line loop, float shortest);

// Loops around everything that has been drawn: one that follows its shape, and the simplest one.
Line silhouette(const Line& line);
Line hull(const Line& line);

} // namespace sketch
