#pragma once

#include "render/RenderTypes.h"
#include "world/Track.h"

// Shows in the editor where the rails are sampled: a dot on both of them at every sample. To compare,
// a second pair of rails runs through as many samples at even distances and cuts the bends short.
class SampleMarks {
public:
    struct Rails {
        CurveSamples samples;         // empty = not shown
        Track::Deviation deviation;   // of the rails between them from the curve
    };

    // To be called when the track, its samples or the choice to compare has changed.
    void measure(const Track& track, const CurveSamples& samples, bool compare);
    void clear();
    bool empty() const { return m_rails.samples.frames.empty(); }
    bool comparing() const { return !m_even.samples.frames.empty(); }

    // The dots face the eye. minSize is the least radius of a control point per unit of distance.
    void append(RenderList& items, const glm::vec3& eye, float minSize);

    const Rails& rails() const { return m_rails; }
    const Rails& even() const { return m_even; }

private:
    Rails m_rails;
    Rails m_even;
    Mesh m_evenMesh;
    Mesh m_disc;
};
