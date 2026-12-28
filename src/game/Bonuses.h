#pragma once

#include "core/Rng.h"

#include <glm/glm.hpp>

#include <array>
#include <vector>

// Useful things that float on the sea for a while and belong to the player who shoots them. This class knows
// when the next one is due, which kind it is and how long its effect lasts; SeaTrainRules finds the places.
class Bonuses {
public:
    enum class Kind { Repair, Spread, Double };
    static constexpr int kKinds = static_cast<int>(Kind::Double) + 1;

    static constexpr float kRepair = 0.25f;     // share of the train's health
    static constexpr float kSpreadTime = 8.0f;  // seconds
    static constexpr float kDoubleTime = 10.0f;
    static constexpr float kStay = 14.0f;       // on the sea
    static constexpr float kWarning = 3.5f;     // before it is gone
    static constexpr float kRadius = 6.5f;      // for bullets
    static constexpr float kScale = 2.2f;       // of the models

    struct Item {
        int id = 0;
        Kind kind = Kind::Repair;
        glm::vec3 position{0.0f}; // of the waterline
        float age = 0.0f;

        glm::vec3 center() const { return position + glm::vec3(0.0f, 5.5f, 0.0f); }
        float left() const { return kStay - age; }
        bool blinksOff() const; // it cannot be seen at this moment of the warning
    };

    void start(std::uint32_t seed);
    void callIn(float seconds) { m_dueIn = seconds; m_called = true; } // the next one, as soon as there is a place for it
    bool due() const { return m_called && m_dueIn <= 0.0f; }
    float waited() const { return due() ? -m_dueIn : 0.0f; } // seconds without a place
    const Item& add(int id, const glm::vec3& position, float health);

    std::vector<Item>& items() { return m_items; }
    const std::vector<Item>& items() const { return m_items; }
    void take(size_t index);    // its effect begins, or begins again
    float left(Kind kind) const { return m_left[static_cast<size_t>(kind)]; } // seconds of its effect
    static float duration(Kind kind);
    void step(float dt);

    // How likely the next one is a repair kit: the worse the train, the more; never when there is nothing to mend.
    static float repairShare(float health);

private:
    Rng m_rng{1};
    std::vector<Item> m_items;
    std::array<float, kKinds> m_left{};
    bool m_called = false;
    float m_dueIn = 0.0f;
    Kind m_last = Kind::Spread; // of the two that take turns
};
