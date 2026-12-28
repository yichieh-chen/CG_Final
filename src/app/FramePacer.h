#pragma once

#include <array>
#include <cstddef>

// Decides by how much the game goes on from one picture to the next.
//
// A monitor shows its pictures at even intervals. The clock of the computer measures them with errors, and they are
// rarely a multiple of 1/60 s. With steps of only that length some pictures would show nothing new and others two
// steps at once, which the eye sees as a stutter. So every picture goes on by the mean of the last intervals.
class FramePacer {
public:
    struct Steps {
        int count;
        float dt; // at most 1/60 s
    };

    FramePacer();
    Steps next(double elapsed); // seconds since the last picture

private:
    static constexpr size_t kIntervals = 16;

    std::array<double, kIntervals> m_intervals;
    size_t m_oldest = 0;
    double m_left = 0.0; // too short for a step so far
};
