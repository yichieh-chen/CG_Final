#pragma once

#include "app/Camera.h"
#include "game/Settings.h"
#include "render/GpuTimer.h"
#include "render/PerformanceTricks.h"
#include "render/PostProcess.h"
#include "render/SceneRenderer.h"
#include "render/Showcase.h"
#include "render/Water.h"
#include "render/WorldRenderer.h"
#include "ui/SketchTool.h"
#include "world/TrackHistory.h"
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
        TrackHistory& history;
        const SketchTool& sketch;
        Settings& settings;
        Showcase& showcase;
        const SceneStats& stats;
        const GpuTimer& gpuTimer;
        double cpuMilliseconds;
        int railSamples;
        const SampleMarks& sampleMarks;
        int particleCount;

        // Set by the panel for the application to carry out.
        bool showBombs = false;
        bool showWhirlpool = false;
        bool frameTrack = false;
        bool lookAtShowcase = false;
        bool lookAtDeviation = false;
        bool toggleSketch = false;
        bool settingsChanged = false;
        bool startTour = false;
        bool decorate = false;
    };
    void draw(Targets& t, float scale);
    // Right edge of the space that the panel covers at its first position.
    static constexpr float kWidth = 332.0f;

private:
    void drawTrain(Targets& t);
    void drawTrack(Targets& t);
    void drawSampling(Targets& t);
    void drawFiles(Targets& t);
    void drawWeather(Targets& t);
    void drawWater(Targets& t);
    void drawRendering(Targets& t);
    void drawPlayer(Targets& t);
    void drawShowcase(Targets& t);
    void drawPerformance(Targets& t);
    void refreshFiles();
    void save(const Track& track, const std::string& name);

    std::vector<std::string> m_files;
    int m_fileIndex = 0;
    char m_saveName[64] = "my_track.txt";
    std::string m_overwrite; // existing file that Save asks about; empty = no question
    std::string m_message;
};
