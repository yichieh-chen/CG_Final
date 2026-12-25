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

    // Text format of the course's sample solution: a count, then 3 or 6 numbers per line.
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

    // Frames for sweeping. Adaptive sampling uses fewer frames where the curve is straight.
    std::vector<Frame> sampleUniform(float spacing) const;
    std::vector<Frame> sampleAdaptive(float maxAngleRadians, float maxSpacing) const;

    unsigned revision() const { return m_revision; }

private:
    void rebuild();

    std::vector<ControlPoint> m_points;
    CurveType m_type = CurveType::BSpline;
    std::vector<float> m_arcTable; // cumulative length at evenly spaced parameters
    float m_length = 0.0f;
    unsigned m_revision = 0;
};
