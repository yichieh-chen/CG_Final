#pragma once

#include "render/RenderTypes.h"
#include "world/Stickers.h"
#include "world/World.h"

#include <optional>
#include <string>
#include <vector>

class StickerBook;

// Puts stickers on the train with the mouse: out of the sheet onto a car, and from place to place on its surface.
class StickerTool {
public:
    struct Mouse {
        glm::vec2 position{0.0f}; // in the window
        bool pressed = false;     // the left button, in this frame and not on a panel
        bool down = false;
        bool overUi = false;
        float wheel = 0.0f;
    };

    bool active() const { return m_active; }
    void start(const World& world);
    void stop();

    // Once per frame while it is active. Returns true when it has used the wheel.
    bool update(World& world, const PassView& view, const glm::vec2& size, const Mouse& mouse);

    // The button went down on a picture of the sheet: the sticker follows the mouse from there. A mere click puts it
    // on the car that the camera looks at.
    void takeFromSheet(const std::string& picture) { m_carried = picture; }
    // Puts a sticker where this point of the window shows the train. False when there is none.
    bool putAt(World& world, const PassView& view, const glm::vec2& size, const glm::vec2& place, const std::string& picture);

    int selected() const { return m_selected; }
    bool dragging() const { return m_dragging; }
    void turn(World& world, float radians); // the selected one, against the clock
    void resize(World& world, float size);
    void remove(World& world);
    void removeAll(World& world);

    bool canUndo() const { return m_current > 0; }
    bool canRedo() const { return m_current + 1 < m_states.size(); }
    void undo(World& world) { restore(world, m_current - 1, canUndo()); }
    void redo(World& world) { restore(world, m_current + 1, canRedo()); }
    // Adds a step when something has changed; call it while no slider or button is held.
    void commit(const World& world);

    // The frame around the selected sticker.
    void draw(const World& world, const PassView& view, const glm::vec2& size) const;

    struct Request {
        bool close = false;
        std::optional<int> lookAt; // this car
        bool otherSide = false;
    };
    Request drawPanel(World& world, StickerBook& book, float width, float scale);
    int car() const { return m_car; } // that the panel shows
    void setCar(int car) { m_car = car; }

private:
    struct CarHit {
        int car = 0;
        glm::mat4 pose{1.0f};
        Ray ray; // in the frame of the car
        stickers::Hit hit;
    };
    static std::optional<CarHit> carUnder(const World& world, const PassView& view, const glm::vec2& size, const glm::vec2& place);
    static int stickerAt(const World& world, const CarHit& at);
    bool move(World& world, const PassView& view, const glm::vec2& size, const glm::vec2& place);
    Sticker* current(World& world) const;
    void restore(World& world, size_t state, bool possible);

    bool m_active = false;
    int m_car = 0;
    int m_selected = -1;
    bool m_dragging = false;
    glm::vec2 m_grip{0.0f}; // from the mouse to the middle of the sticker
    glm::vec2 m_last{0.0f}; // place of the mouse in the last frame
    float m_turned = 0.0f;  // from the natural upright position, in radians
    std::string m_carried;
    std::vector<std::vector<Sticker>> m_states;
    size_t m_current = 0;
};
