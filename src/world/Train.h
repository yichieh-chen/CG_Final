#pragma once

#include "world/Track.h"

#include <vector>

struct TrainCarPose {
    glm::mat4 body{1.0f};        // origin on the rail plane midway between the bogies, +Z forward
    glm::mat4 frontBogie{1.0f};  // each bogie sits on the track and swivels on its own
    glm::mat4 rearBogie{1.0f};
    glm::vec3 center{0.0f};      // middle of the body, for culling and hit tests
    double frontRolled = 0.0;    // distance that each bogie has covered, for its wheels; falls when moving back
    double rearRolled = 0.0;
};

// A train of rigid cars. Car 0 is the locomotive.
class Train {
public:
    static constexpr float kCarLength = 10.0f; // body length
    static constexpr float kCarGap = 1.5f;
    static constexpr float kBogieSpacing = 6.0f;

    bool running = false;
    bool useArcLength = true;  // off: advance by curve parameter, to show the difference
    bool usePhysics = false;   // energy conservation with friction and a chain lift; always by arc length
    float cruiseSpeed = 25.0f; // units per second without physics; chain speed with it
    float boost = 0.0f;        // extra speed from gameplay, negative to brake
    float lean = 0.0f;         // radians that the cars tip over the right rail, or the left one below 0
    // While this is not empty, the cars are where it says and not on the rails, front to rear: for flights and falls.
    std::vector<TrainCarPose> loose;

    int carCount() const { return m_carCount; }
    void setCarCount(int count); // clamped to 1..8

    void update(const Track& track, float dt);    // does nothing while !running
    void nudge(const Track& track, float distance); // manual move, either direction
    void place(const Track& track, float s);        // puts the train there at rest
    void relabel(const Track& track, float s);      // same place on an edited track, so the wheels stay still

    float position() const { return m_s; }     // arc length of the locomotive's front bogie
    float speed() const { return m_speed; }    // current speed, units per second
    float acceleration() const { return m_acceleration; } // along the track
    bool descending() const { return m_descending; }      // riders raise their hands
    float handsUp() const { return m_handsUp; } // 0..1, how far the wave of raised hands has run through the train

    TrainCarPose carPose(const Track& track, int car) const;
    Frame riderFrame(const Track& track) const; // eye position and orientation for the ride camera

private:
    void advanceByCruise(const Track& track, float dt);
    void advanceByPhysics(const Track& track, float dt);
    float meanHeight(const Track& track, float s) const;
    void moveTo(const Track& track, float s);

    int m_carCount = 4;
    float m_s = 0.0f;
    double m_rolled = 0.0; // like m_s, but keeps counting from lap to lap
    float m_speed = 0.0f;
    float m_throttle = 0.0f; // speed asked for, which differs from m_speed when moving by parameter
    float m_acceleration = 0.0f;
    bool m_descending = false;
    float m_handsUp = 0.0f;
};
