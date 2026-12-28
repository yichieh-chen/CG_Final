#pragma once

#include <glm/glm.hpp>

// The place of the crosshair while it stands for the captured pointer. It is kept as a share of the
// window, so that a new size of the window leaves it at the same spot of the picture.
class AimPointer {
public:
    void center() { m_share = glm::dvec2(0.5); }
    void place(const glm::dvec2& pointer, const glm::vec2& window);
    // For a pointer without borders: take over where it is, then move by its steps times the speed.
    void hold(const glm::dvec2& pointer) { m_pointer = pointer; }
    void follow(const glm::dvec2& pointer, const glm::vec2& window, float speed);

    glm::vec2 position(const glm::vec2& window) const; // always on a pixel of the window

private:
    glm::dvec2 m_share{0.5};
    glm::dvec2 m_pointer{0.0}; // where it was last
};
