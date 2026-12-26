#include "world/CurveFit.h"

CurveFit fitClosedBSpline(const std::vector<glm::vec3>& loop, int)
{
    return {loop, 0.0f};
}
