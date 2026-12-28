#pragma once

#include <glm/glm.hpp>

// Deterministic value noise in [-1, 1].
float valueNoise(const glm::vec3& p, unsigned seed);
// Sum of octaves, each with twice the frequency and half the amplitude; still in [-1, 1].
float fractalNoise(glm::vec3 p, int octaves, unsigned seed);
