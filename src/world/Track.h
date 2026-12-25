#pragma once

#include "core/Frame.h"

#include <string>
#include <vector>

struct ControlPoint {
    glm::vec3 position{0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
};

enum class CurveType { Linear, Cardinal, BSpline };

// Closed track. Every edit goes through a member function, which rebuilds the
// arc-length table and bumps revision() so that meshes know when to rebuild.
class Track {
public:
    static constexpr int kMinPoints = 4;

    Track(); // the template's default four points

    const std::vector<ControlPoint>& points() const { return m_points; }
    void setPoints(std::vector<ControlPoint> points); // throws std::invalid_argument below kMinPoints
    void setPoint(int index, const ControlPoint& point);
    int insertAfter(int index);   // splits the segment, returns the new point's index
    bool removePoint(int index);  // false when only kMinPoints are left
    void reset();
    // Where the editor lets a point go: on the drawn sea, above its floor and below the top view's camera.
    static glm::vec3 clampToEditArea(const glm::vec3& position);

    // Text format of the course's sample solution: a count, then 3 or 6 numbers per line.
    // The count is an upper limit, as in the sample solution: spiral.txt says 25 and has 24 points.
    void load(const std::string& path);       // throws std::runtime_error, leaves the track unchanged
    void save(const std::string& path) const; // throws std::runtime_error

    CurveType curveType() const { return m_type; }
    void setCurveType(CurveType type);

    // Parameter u is in [0, points().size()) and wraps. Arc length s is in [0, length()) and wraps.
    float length() const { return m_length; }
    float paramAt(float s) const;
    float arcLengthAt(float u) const;
    Frame frameAtParam(float u) const;
    Frame frameAt(float s) const { return frameAtParam(paramAt(s)); }

    // Frames for sweeping a closed path; the first frame is not repeated at the end. Adaptive
    // sampling uses fewer frames where the curve is straight. A linear track gets extra frames
    // around each corner, with the corner frame facing halfway between the two directions.
    std::vector<Frame> sampleUniform(float spacing) const;
    std::vector<Frame> sampleAdaptive(float maxAngleRadians, float maxSpacing) const;

    unsigned revision() const { return m_revision; }

private:
    glm::vec3 evaluate(float u, int derivative) const;
    glm::vec3 tangentAt(float u) const;
    float speedIntegral(float from, float to) const;
    std::vector<Frame> sample(float maxAngleRadians, float maxSpacing) const;
    void rebuild();
    void rebuildUps();

    std::vector<ControlPoint> m_points;
    CurveType m_type = CurveType::BSpline;
    std::vector<float> m_arcTable; // cumulative length at evenly spaced parameters
    std::vector<glm::vec3> m_upTable; // up vectors at the same parameters
    float m_length = 0.0f;
    unsigned m_revision = 0;
};
