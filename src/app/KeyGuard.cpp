#include "app/KeyGuard.h"

#ifdef _WIN32

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <imm.h>

namespace {

template <typename Aid>
DWORD flagsOf(UINT get)
{
    Aid aid{};
    aid.cbSize = sizeof(Aid);
    SystemParametersInfoW(get, sizeof(Aid), &aid, 0);
    return aid.dwFlags;
}

template <typename Aid>
void setFlags(UINT get, UINT set, DWORD flags)
{
    Aid aid{};
    aid.cbSize = sizeof(Aid);
    if (!SystemParametersInfoW(get, sizeof(Aid), &aid, 0) || aid.dwFlags == flags)
        return;
    aid.dwFlags = flags;
    SystemParametersInfoW(set, sizeof(Aid), &aid, 0); // until the end of the session, not for ever
}

} // namespace

KeyGuard::KeyGuard(GLFWwindow* window)
{
    ImmAssociateContext(glfwGetWin32Window(window), nullptr);
}

void KeyGuard::watch(bool inFront)
{
    if (inFront == m_inFront)
        return;
    m_inFront = inFront;
    if (inFront) {
        m_stickyKeys = flagsOf<STICKYKEYS>(SPI_GETSTICKYKEYS);
        m_filterKeys = flagsOf<FILTERKEYS>(SPI_GETFILTERKEYS);
    }
    const auto wanted = [inFront](DWORD before, DWORD inUse, DWORD questions) { return inFront && !(before & inUse) ? before & ~questions : before; };
    setFlags<STICKYKEYS>(SPI_GETSTICKYKEYS, SPI_SETSTICKYKEYS, wanted(m_stickyKeys, SKF_STICKYKEYSON, SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY));
    setFlags<FILTERKEYS>(SPI_GETFILTERKEYS, SPI_SETFILTERKEYS, wanted(m_filterKeys, FKF_FILTERKEYSON, FKF_HOTKEYACTIVE | FKF_CONFIRMHOTKEY));
}

#else

KeyGuard::KeyGuard(GLFWwindow*) {}

void KeyGuard::watch(bool inFront)
{
    m_inFront = inFront;
}

#endif
