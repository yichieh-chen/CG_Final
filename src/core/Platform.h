#pragma once

#include <string>

// What Windows needs and other systems do not.
namespace platform {

// A double click on the program also opens a black terminal window, which nobody needs.
void closeOwnTerminal();

// In the terminal, or in a box if there is none.
void showError(const std::string& text);

} // namespace platform
