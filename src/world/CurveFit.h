#pragma once

#include <glm/glm.hpp>

#include <vector>

// The closed uniform cubic B-spline that comes closest to a loop of points, by least squares.
struct CurveFit {
    std::vector<glm::vec3> controls;
    std::vector<float> places; // of the points on the curve, as the parameter of a track
    float worst = 0.0f;        // distance from a point to the curve
};
CurveFit fitClosedBSpline(const std::vector<glm::vec3>& loop, int controlCount);
// With as few control points as bring the curve within the tolerance, or else with the most.
CurveFit fitClosedBSpline(const std::vector<glm::vec3>& loop, float tolerance, int least, int most);
