#pragma once

#include <string>

// Finds the assets folder: the source tree first, so that shader edits need no
// rebuild, then next to the executable for a copied build.
void initAssets(const char* argv0);
std::string assetPath(const std::string& relative); // e.g. "shaders/scene.vert"
