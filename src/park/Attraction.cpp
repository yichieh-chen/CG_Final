#include "park/Attraction.h"

#include <glm/gtc/matrix_transform.hpp>

namespace park {

PassView viewOf(const Shot& shot, float aspect)
{
    PassView view;
    view.eye = shot.eye;
    const glm::vec3 forward = glm::normalize(shot.target - shot.eye);
    const glm::vec3 up = std::abs(forward.y) > 0.99f ? glm::vec3(0.0f, 0.0f, -1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    view.view = glm::rotate(glm::mat4(1.0f), shot.roll, glm::vec3(0.0f, 0.0f, 1.0f)) * glm::lookAt(shot.eye, shot.target, up);
    view.projection = glm::perspective(shot.fov, aspect, 0.5f, 1500.0f);
    return view;
}

Prop meshProp(const std::shared_ptr<const MeshData>& mesh, const glm::mat4& transform, const glm::vec4& tint, bool emissive)
{
    Prop prop;
    prop.mesh = mesh;
    prop.transform = transform;
    prop.tint = tint;
    prop.emissive = emissive;
    return prop;
}

glm::vec2 onCanvas(const PassView& view, const glm::vec3& point)
{
    const glm::vec4 clip = view.projection * view.view * glm::vec4(point, 1.0f);
    if (clip.w < 0.1f)
        return glm::vec2(-1e4f);
    const float aspect = view.projection[1][1] / view.projection[0][0];
    return {360.0f * aspect * (1.0f + clip.x / clip.w), 360.0f * (1.0f - clip.y / clip.w)};
}

Input aimAt(const PassView& view, const glm::vec3& target)
{
    Input input;
    input.aim = {view.eye, glm::normalize(target - view.eye)};
    input.pointer = onCanvas(view, target);
    return input;
}

std::unique_ptr<Attraction> makeRide(RideId id, const std::function<bool(RideId)>& restored)
{
    switch (id) {
    case RideId::Rockets: return makeRockets();
    case RideId::PirateShip: return makePirateShip();
    case RideId::FerrisWheel: return makeFerrisWheel();
    case RideId::Coaster: return makeCoaster();
    case RideId::GhostHouse: return makeGhostHouse();
    case RideId::InkCircle: return makeInkCircle();
    case RideId::Dragon: break;
    }
    return makeDragon(restored);
}

} // namespace park
