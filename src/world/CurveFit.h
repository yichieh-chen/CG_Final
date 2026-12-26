#pragma once

#include <glm/glm.hpp>

#include <vector>

// The closed uniform cubic B-spline that comes closest to a drawn loop, by least squares.
struct CurveFit {
    std::vector<glm::vec3> controls;
    float worst = 0.0f; // distance from a drawn point to the curve
};
CurveFit fitClosedBSpline(const std::vector<glm::vec3>& loop, int controlCount);
