// That Windows leaves the keys to the game, and that its settings are afterwards as they were.
#include "app/KeyGuard.h"
#include "check.h"

#ifdef _WIN32

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <imm.h>

namespace {

// How Windows is set up at first: the shortcuts ask, the aids themselves are off.
constexpr DWORD kStickyKeys = SKF_AVAILABLE | SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY | SKF_HOTKEYSOUND | SKF_INDICATOR;
constexpr DWORD kFilterKeys = FKF_AVAILABLE | FKF_HOTKEYACTIVE | FKF_CONFIRMHOTKEY | FKF_HOTKEYSOUND | FKF_INDICATOR;

STICKYKEYS stickyKeys()
{
    STICKYKEYS keys{};
    keys.cbSize = sizeof(keys);
    CHECK(SystemParametersInfoW(SPI_GETSTICKYKEYS, sizeof(keys), &keys, 0));
    return keys;
}

FILTERKEYS filterKeys()
{
    FILTERKEYS keys{};
    keys.cbSize = sizeof(keys);
    CHECK(SystemParametersInfoW(SPI_GETFILTERKEYS, sizeof(keys), &keys, 0));
    return keys;
}

void set(STICKYKEYS sticky, FILTERKEYS filter)
{
    CHECK(SystemParametersInfoW(SPI_SETSTICKYKEYS, sizeof(sticky), &sticky, 0));
    CHECK(SystemParametersInfoW(SPI_SETFILTERKEYS, sizeof(filter), &filter, 0));
}

void testInputMethod(GLFWwindow* window)
{
    const HWND handle = glfwGetWin32Window(window);
    const HIMC context = ImmCreateContext();
    ImmAssociateContext(handle, context);
    const HIMC before = ImmGetContext(handle);
    ImmReleaseContext(handle, before);
    CHECK(before == context);

    const KeyGuard keys(window);
    CHECK(ImmGetContext(handle) == nullptr);
    ImmDestroyContext(context);
}

void testShortcuts(GLFWwindow* window)
{
    STICKYKEYS sticky = stickyKeys();
    FILTERKEYS filter = filterKeys();
    sticky.dwFlags = kStickyKeys;
    filter.dwFlags = kFilterKeys;
    set(sticky, filter);
    const auto untouched = [&] {
        const FILTERKEYS now = filterKeys();
        return stickyKeys().dwFlags == kStickyKeys && now.dwFlags == kFilterKeys && now.iWaitMSec == filter.iWaitMSec
            && now.iDelayMSec == filter.iDelayMSec && now.iRepeatMSec == filter.iRepeatMSec && now.iBounceMSec == filter.iBounceMSec;
    };
    CHECK(untouched());
    {
        KeyGuard keys(window);
        CHECK(untouched()); // the window is not in front yet
        for (int i = 0; i < 2; ++i) {
            keys.watch(true);
            CHECK(stickyKeys().dwFlags == (kStickyKeys & ~static_cast<DWORD>(SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY)));
            CHECK(filterKeys().dwFlags == (kFilterKeys & ~static_cast<DWORD>(FKF_HOTKEYACTIVE | FKF_CONFIRMHOTKEY)));
            keys.watch(true);
            keys.watch(false);
            CHECK(untouched());
        }
        keys.watch(true);
    }
    CHECK(untouched()); // the program has ended while it was in front

    // Somebody who uses the aid also needs its shortcut.
    sticky.dwFlags = kStickyKeys | SKF_STICKYKEYSON;
    set(sticky, filter);
    KeyGuard keys(window);
    keys.watch(true);
    CHECK(stickyKeys().dwFlags == sticky.dwFlags);
    CHECK(filterKeys().dwFlags != kFilterKeys);
    keys.watch(false);
    CHECK(stickyKeys().dwFlags == sticky.dwFlags);
    CHECK(filterKeys().dwFlags == kFilterKeys);
}

} // namespace

int main()
{
    CHECK(glfwInit());
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    GLFWwindow* window = glfwCreateWindow(320, 180, "test", nullptr, nullptr);
    CHECK(window);
    const STICKYKEYS sticky = stickyKeys();
    const FILTERKEYS filter = filterKeys();
    testInputMethod(window);
    testShortcuts(window);
    set(sticky, filter);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

#else

int main()
{
    KeyGuard keys(nullptr); // nothing to guard on other systems
    keys.watch(true);
    return 0;
}

#endif
