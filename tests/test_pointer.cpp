// The crosshair that follows the captured pointer.
#include "check.h"
#include "app/AimPointer.h"

namespace {

constexpr glm::vec2 kWindow(1280.0f, 720.0f);

bool near(const glm::vec2& a, const glm::vec2& b)
{
    return glm::distance(a, b) < 0.01f;
}

void testSpeed()
{
    for (const float speed : {0.2f, 1.0f, 2.0f}) {
        AimPointer crosshair;
        const glm::vec2 start = crosshair.position(kWindow);
        CHECK(near(start, 0.5f * (kWindow - 1.0f)));
        crosshair.hold({5000.0, -300.0}); // wherever the pointer is, taking it over moves nothing
        CHECK(crosshair.position(kWindow) == start);
        crosshair.follow({5000.0, -300.0}, kWindow, speed);
        CHECK(crosshair.position(kWindow) == start);
        crosshair.follow({5030.0, -340.0}, kWindow, speed);
        CHECK(near(crosshair.position(kWindow), start + speed * glm::vec2(30.0f, -40.0f)));
    }
}

void testBorders()
{
    AimPointer crosshair;
    crosshair.hold({0.0, 0.0});
    crosshair.follow({9000.0, 9000.0}, kWindow, 1.5f);
    CHECK(near(crosshair.position(kWindow), kWindow - 1.0f)); // the last pixel, not one outside
    crosshair.follow({8990.0, 8980.0}, kWindow, 1.5f); // comes back at once, however far the hand went
    CHECK(near(crosshair.position(kWindow), kWindow - 1.0f - glm::vec2(15.0f, 30.0f)));
    crosshair.follow({-9000.0, -9000.0}, kWindow, 1.5f);
    CHECK(near(crosshair.position(kWindow), glm::vec2(0.0f)));
    crosshair.place({-5.0, 3000.0}, kWindow);
    CHECK(near(crosshair.position(kWindow), glm::vec2(0.0f, 719.0f)));
    crosshair.place({3.0, 4.0}, glm::vec2(1.0f)); // a window that is just being closed
    CHECK(near(crosshair.position(glm::vec2(1.0f)), glm::vec2(1.0f)));
}

void testDrift()
{
    // Ten minutes of small circles end where they began.
    AimPointer crosshair;
    crosshair.hold({0.0, 0.0});
    for (int i = 1; i <= 36000; ++i) {
        const double angle = 0.0174532925199433 * static_cast<double>(i);
        crosshair.follow(100.0 * glm::dvec2(glm::sin(angle), 1.0 - glm::cos(angle)), kWindow, 0.35f);
    }
    CHECK(near(crosshair.position(kWindow), 0.5f * (kWindow - 1.0f)));
}

void testNewSize()
{
    AimPointer crosshair;
    crosshair.place({320.0, 540.0}, kWindow);
    const glm::vec2 larger(2560.0f, 1440.0f);
    CHECK(glm::distance(crosshair.position(larger), glm::vec2(640.0f, 1080.0f)) < 1.0f);
    CHECK(near(crosshair.position(kWindow), glm::vec2(320.0f, 540.0f)));
    // A step is as long in pixels as before, not as a share of the window.
    crosshair.hold({0.0, 0.0});
    const glm::vec2 before = crosshair.position(larger);
    crosshair.follow({10.0, 0.0}, larger, 0.5f);
    CHECK(near(crosshair.position(larger), before + glm::vec2(5.0f, 0.0f)));
}

} // namespace

int main()
{
    testSpeed();
    testBorders();
    testDrift();
    testNewSize();
    return 0;
}
