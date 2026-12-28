#pragma once

#include "gfx/Mesh.h"
#include "gfx/Texture.h"
#include "render/ArtStyle.h"

#include <functional>
#include <vector>

// Values match the MATERIAL_* constants in assets/shaders/scene.frag.
enum class Material { Plain = 0, Terrain = 1, Rock = 2, Metal = 3, Emissive = 4, Cave = 5, Ink = 6, Marker = 7, Rail = 8, Sticker = 9 };

struct RenderItem {
    const Mesh* mesh = nullptr;
    glm::mat4 model{1.0f};       // ignored when instanced
    glm::vec4 tint{1.0f};
    Material material = Material::Plain;
    bool instanced = false;
    bool castShadow = true;
    bool sways = false;          // in the wind, as its uv says; see wind.glsl
    glm::vec3 crown{0.0f};       // of a palm that sways
    bool reflected = true;       // off: marks for the person at the screen
    float dissolve = 0.0f;       // 0 = intact, 1 = gone
    float rage = 0.0f;           // 0..2: what is blue turns violet, then red
    bool creature = false;       // gets a line of light along its edges after sunset
    bool seeThrough = false;     // opens around FrameContext::aim
    bool wireframe = false;      // edges only, a little in front of the surface
    const Texture* picture = nullptr; // of a sticker
    int layer = 0;               // stickers with a higher one lie on top
};
using RenderList = std::vector<RenderItem>;

struct PassView {
    glm::mat4 view{1.0f};
    glm::mat4 projection{1.0f};
    glm::vec3 eye{0.0f};
    glm::vec4 clipPlane{0.0f};   // keeps points with dot(plane, vec4(p, 1)) >= 0; zero = no clipping
    float resolution = 1.0f;     // of the target relative to the frame
    bool wholeSky = true;        // off: the clip plane cuts the sky too
};

// The light of a lighthouse: two opposite cones that turn around its lamp.
struct Beam {
    glm::vec3 lamp{0.0f};
    glm::vec3 axis{1.0f, 0.0f, 0.0f}; // of one of them, unit length
};

// How much work a picture may cost. It comes from the quality level, see render/Quality; the values here are
// those of High. These are limits next to the switches of the user: what is switched off stays off.
struct RenderBudget {
    int mostPixels = 0;        // of the picture that is drawn; a larger window gets it enlarged. 0 = no limit
    int shading = 2;           // work for one pixel of the scene, 0 to 2: uShading in scene.frag
    int shadingInWater = 2;    // the same for the mirrored view and the view below the water
    int shadowSize = 2048;     // of both maps of the sun
    int refractionDivisor = 1; // of width and height of the view below the water
    int surfaceCells = 352;    // per side of the grid of the sea; a multiple of 16
    int causticSize = 1024;    // of the map
    int causticCells = 288;    // per side of the grid of light rays; a multiple of 16
    int skySize = 512;         // of a side of the cube map that the water mirrors
    bool smallFormats = false; // 8 instead of 16 bytes for colour and normal of a pixel
};

struct FrameContext {
    PassView camera;
    glm::vec3 sunDirection{0.0f, 1.0f, 0.0f}; // towards the sun
    float time = 0.0f;
    glm::vec2 seaCenter{0.0f}; // World::seaCenter
    int width = 0;         // of the picture that is drawn
    int height = 0;
    int outputWidth = 0;   // of the window, which it may be enlarged to
    int outputHeight = 0;
    RenderBudget budget;
    bool complete = false; // spreads no work over several pictures, so that none depends on the one before
    // The weather, see world/Weather.h. All of it is 0 in the golden evening light.
    float dusk = 0.0f;
    float storm = 0.0f;
    float flash = 0.0f;    // of lightning: only silhouettes are left
    float glow = 0.0f;     // its light in the clouds
    int strikes = 0;       // so far
    float strikeAge = 0.0f; // seconds since the last one began
    glm::vec4 bolt{0.0f};  // where it hits the sea, and how high above it begins
    float wind = 0.0f;     // how far palms sway, 0 = not at all
    bool cloudsMove = false;
    float rain = 0.0f;     // 0..1, how much of it falls
    std::vector<Beam> beams; // of all lighthouses; they shine when it gets dark
    std::vector<glm::vec4> wakes; // of the boats, at most 4: x and z of the stern, and the velocity
    ArtStyle style = ArtStyle::Comic; // uStyle in common.glsl
    glm::vec2 comic{1.0f}; // flat bands and halftone dots, 1 = on; uComic in style.glsl
    // The player aims there: what is his own and in the way turns into dots. Zero = off.
    glm::vec3 aim{0.0f};
    bool fromGun = false; // the view of a round: the light cones must not hide what the player has to see

    // Dots and ink lines are designed for a height of 720 pixels and grow with the picture.
    float pixelScale() const { return static_cast<float>(height) / 720.0f; }
    glm::vec4 mood() const { return {dusk, storm, flash, wind}; } // uMood in common.glsl
};

// Draws the sky and all opaque scene items into the bound framebuffer. The
// water code calls it for the reflection and refraction views.
using DrawSceneFn = std::function<void(const PassView&)>;

constexpr float kWaterLevel = 0.0f;
constexpr float kSeaFloorY = -18.0f;
constexpr float kWaterHalfSize = 400.0f; // drawn water plane, around World::seaCenter
constexpr float kRippleHalfSize = 200.0f; // area covered by the wave-equation simulation
