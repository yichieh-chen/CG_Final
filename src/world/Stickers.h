#pragma once

#include "core/MeshData.h"
#include "core/Picking.h"

#include <optional>
#include <string>
#include <vector>

// A picture on the skin of a car. Its place belongs to the car, so it goes along with the train.
struct Sticker {
    static constexpr float kSmallest = 0.6f;
    static constexpr float kLargest = 5.0f;

    std::string picture;               // name of one of stickerart::names(), or a file of the user
    int body = 0;                      // see carBody()
    glm::vec3 position{0.0f};          // of its middle, in the frame of the car
    glm::vec3 normal{1.0f, 0.0f, 0.0f}; // away from the car, unit length
    glm::vec3 up{0.0f, 1.0f, 0.0f};    // of the picture, square to the normal
    float size = 2.0f;                 // side of the square

    glm::vec3 right() const { return glm::cross(up, normal); }
    bool operator==(const Sticker& s) const
    {
        return picture == s.picture && body == s.body && position == s.position && normal == s.normal && up == s.up && size == s.size;
    }
    bool operator!=(const Sticker& s) const { return !(*this == s); }
};

namespace stickers {

// Stickers stay on their car when the train gets longer or shorter: the locomotive is body 0, the caboose
// at the end kCaboose, and the passenger cars count from 1.
constexpr int kCaboose = -1;
int bodyOfCar(int car, int carCount);
std::optional<int> carOfBody(int body, int carCount); // nothing while the train is too short for it
const MeshData& carBody(int body);                    // what a sticker can be put on

struct Hit {
    float distance = 0.0f;
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f}; // smooth, towards the origin of the ray
};
std::optional<Hit> hitSurface(const MeshData& mesh, const Ray& ray); // front faces only

// Mean normal of the surface that a sticker of this size would cover, so that it does not tilt over every small trim.
glm::vec3 meanNormal(const MeshData& mesh, const Ray& ray, const Hit& hit, float size);

// The part of the body below the sticker: its triangles, cut at the four edges of the square, with the place in
// the picture as uv. So the sticker bends with the boiler and lies on window frames.
MeshData cutOut(const MeshData& body, const Sticker& sticker);

// Place of a point of the car in the picture, 0..1 in both directions; nothing beside it.
std::optional<glm::vec2> placeIn(const Sticker& sticker, const glm::vec3& point);

bool save(const std::vector<Sticker>& all, const std::string& path);
std::vector<Sticker> load(const std::string& path); // skips lines that make no sense; empty when there is no file

} // namespace stickers
