#include "app/AimPointer.h"

namespace {

glm::dvec2 lastPixel(const glm::vec2& window)
{
    return glm::max(glm::dvec2(window) - 1.0, 1.0);
}

} // namespace

void AimPointer::place(const glm::dvec2& pointer, const glm::vec2& window)
{
    m_share = glm::clamp(pointer / lastPixel(window), 0.0, 1.0);
}

void AimPointer::follow(const glm::dvec2& pointer, const glm::vec2& window, float speed)
{
    const glm::dvec2 step = static_cast<double>(speed) * (pointer - m_pointer);
    m_pointer = pointer;
    m_share = glm::clamp(m_share + step / lastPixel(window), 0.0, 1.0);
}

glm::vec2 AimPointer::position(const glm::vec2& window) const
{
    return glm::vec2(m_share * lastPixel(window));
}
