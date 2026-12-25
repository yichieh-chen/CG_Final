#pragma once

#include "app/Camera.h"
#include "render/PostProcess.h"
#include "render/SceneRenderer.h"
#include "render/Water.h"
#include "render/WorldRenderer.h"
#include "world/World.h"

#include <string>
#include <vector>

// The controls of the course template, plus a switch for every graded effect.
class EditorPanel {
public:
    EditorPanel();

    struct Targets {
        World& world;
        Camera& camera;
        Water& water;
        SceneRenderer& scene;
        PostSettings& post;
        WorldViewSettings& view;
        bool& headlight;
        const SceneStats& stats;
        int railFrames;
        int particleCount;
    };
    void draw(Targets& t);

private:
    void drawTrain(Targets& t);
    void drawTrack(Targets& t);
    void drawWater(Targets& t);
    void drawRendering(Targets& t);
    void refreshFiles();

    std::vector<std::string> m_files;
    int m_fileIndex = 0;
    char m_saveName[64] = "my_track.txt";
    std::string m_message;
};
