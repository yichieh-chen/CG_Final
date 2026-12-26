#include "core/Platform.h"

#include <cstdio>

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// A laptop with two graphics cards gives a program the slow one, unless it exports these names.
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) DWORD AmdPowerXpressRequestHighPerformance = 1;
}

namespace {
bool g_hasTerminal = true;
}

void platform::closeOwnTerminal()
{
    DWORD processes[2] = {};
    const DWORD count = GetConsoleProcessList(processes, 2);
    if (count == 0 || (count == 1 && FreeConsole()))
        g_hasTerminal = false;
}

void platform::showError(const std::string& text)
{
    std::fprintf(stderr, "Fatal: %s\n", text.c_str());
    if (!g_hasTerminal)
        MessageBoxA(nullptr, text.c_str(), "Sea Train", MB_OK | MB_ICONERROR);
}

#else

void platform::closeOwnTerminal() {}

void platform::showError(const std::string& text)
{
    std::fprintf(stderr, "Fatal: %s\n", text.c_str());
}

#endif
