#include "render/HeightMapSequence.h"

#include "core/Assets.h"
#include "gfx/Mesh.h"
#include "render/GlStateScope.h"

#include <stb_image.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int kFrameCount = 200;
constexpr int kFrameSize = 256; // half the resolution of the files
constexpr float kFramesPerSecond = 30.0f;

bool loadHalved(int index, unsigned char* out)
{
    char name[32];
    std::snprintf(name, sizeof(name), "textures/waves/%03d.png", index);
    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char* pixels = stbi_load(assetPath(name).c_str(), &width, &height, &channels, 1);
    const bool ok = pixels && width == 2 * kFrameSize && height == 2 * kFrameSize;
    if (ok) {
        for (int y = 0; y < kFrameSize; ++y) {
            const unsigned char* row = pixels + 2 * y * width;
            for (int x = 0; x < kFrameSize; ++x) {
                const int sum = row[2 * x] + row[2 * x + 1] + row[2 * x + width] + row[2 * x + width + 1];
                *out++ = static_cast<unsigned char>((sum + 2) / 4);
            }
        }
    }
    stbi_image_free(pixels);
    return ok;
}

} // namespace

HeightMapSequence::HeightMapSequence()
    : m_surface(kFrameSize, kFrameSize, {GL_RGBA16F}, 0), m_blendShader("fullscreen.vert", "water_heightmap.frag")
{
    constexpr size_t frameBytes = static_cast<size_t>(kFrameSize) * kFrameSize;
    std::vector<unsigned char> pixels(frameBytes * kFrameCount);
    std::atomic<int> next{0};
    std::atomic<bool> ok{true};
    const auto work = [&] {
        for (int i = next++; i < kFrameCount; i = next++) {
            if (!loadHalved(i, pixels.data() + frameBytes * static_cast<size_t>(i)))
                ok = false;
        }
    };
    std::vector<std::thread> threads;
    for (unsigned i = 1; i < std::min(std::thread::hardware_concurrency(), 8u); ++i)
        threads.emplace_back(work);
    work();
    for (std::thread& thread : threads)
        thread.join();
    if (!ok)
        throw std::runtime_error("cannot load the images in textures/waves (200 files of 512x512)");

    glGenTextures(1, &m_frames);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_frames);
    GLint alignment = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R8, kFrameSize, kFrameSize, kFrameCount, 0, GL_RED, GL_UNSIGNED_BYTE,
                 pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);

    m_surface.color().bind(0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    if (GLAD_GL_EXT_texture_filter_anisotropic)
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 2.0f); // enough for the coarse levels that water.frag asks for
}

HeightMapSequence::~HeightMapSequence()
{
    glDeleteTextures(1, &m_frames);
}

void HeightMapSequence::update(float time)
{
    const GlStateScope restore;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    m_surface.bind();
    m_blendShader.use();
    m_blendShader.set("uFrames", 0);
    m_blendShader.set("uFrame", std::fmod(std::max(time, 0.0f) * kFramesPerSecond, static_cast<float>(kFrameCount)));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_frames);
    drawFullscreenTriangle();
    m_surface.color().bind(0);
    glGenerateMipmap(GL_TEXTURE_2D);
}
