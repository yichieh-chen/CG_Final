#pragma once

#include "game/Terrain.h"
#include "render/RenderTypes.h"

#include <optional>
#include <vector>

struct TunnelPassage {
    glm::vec3 eye{0.0f}; // behind the car of the gun, low enough for a tunnel
    float share = 0.0f;  // how much the eye has to be there
};

// Third-person view behind and above the gun. It is carried along by the
// train's heading and turns when the player aims towards the edge of the
// picture, so small corrections do not move it. It also turns by itself, slowly,
// towards a point of interest until the player steers the other way. While it is
// frozen it only keeps that point inside the picture. It follows the train through
// tunnels, unless there is something to look at elsewhere: then it rises over the hill. In a loop or a
// corkscrew, where the rails go over the train, it goes around them.
class ChaseCamera {
public:
    static TunnelPassage passage(const World& world, const Terrain& terrain);
    static std::vector<glm::vec3> railsAround(const World& world); // points on those near the gun

    // gun is the turret's pivot, car the pose of the car it stands on.
    void reset(const glm::vec3& gun, const glm::mat4& car);
    void update(const glm::vec3& gun, const glm::mat4& car, const glm::vec3& aim, const Terrain& terrain, bool frozen, float dt,
                const std::optional<glm::vec3>& interest = std::nullopt, const TunnelPassage& passage = {}, const std::vector<glm::vec3>& rails = {});

    PassView view(float aspect) const; // width / height
    const glm::vec3& eye() const { return m_eye; }

private:
    void followHeading(const glm::mat4& car, float blend, float most); // radians
    void lead(const glm::vec3& interest, float comfort, float dt);
    float yaw() const { return m_heading + (1.0f - m_inside) * m_turn; } // in a tunnel only ahead
    float angleTo(const glm::vec3& point) const; // to the side, from where the view points outside of tunnels
    glm::vec3 forward() const;
    glm::vec3 wantedEye(const glm::vec3& gun) const;

    float m_heading = 0.0f; // of the train, smoothed
    float m_turn = 0.0f;    // relative to it
    float m_lead = 0.0f;    // 0..1, how much the player lets the view lead
    float m_pitch = -0.2f;
    float m_tilt = 0.0f;    // part of the pitch that follows the pointer
    float m_inside = 0.0f;  // share of the way into a tunnel
    bool m_through = false; // the next tunnel; decided in front of it
    glm::vec3 m_eye{0.0f};
};
