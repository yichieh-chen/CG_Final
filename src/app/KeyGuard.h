#pragma once

struct GLFWwindow;

// Keeps Windows from taking keys that belong to the game. On other systems it does nothing.
class KeyGuard {
public:
    // An input method, as for Chinese, would catch letters and digits to make signs of them: the window gets none.
    explicit KeyGuard(GLFWwindow* window);
    ~KeyGuard() { watch(false); }
    KeyGuard(const KeyGuard&) = delete;
    KeyGuard& operator=(const KeyGuard&) = delete;

    // Shift is for the dash. Pressed five times, Windows would ask whether keys shall stick; held for eight seconds,
    // whether they shall be filtered. Both questions are off while the window is in front, unless the aid is in use.
    void watch(bool inFront);

private:
    bool m_inFront = false;
    unsigned long m_stickyKeys = 0; // the settings as they were
    unsigned long m_filterKeys = 0;
};
