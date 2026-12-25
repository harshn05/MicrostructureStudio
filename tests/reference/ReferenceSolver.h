#pragma once

#include <limits>
#include <vector>

namespace reference
{
struct GrainEvent
{
    double x;
    double y;
    double birth;
    double velocity;
};

struct PixelState
{
    int owner = -1;
    double arrival = std::numeric_limits<double>::infinity();
};

struct Result
{
    int width = 0;
    int height = 0;
    std::vector<PixelState> pixels;
    int transformed_pixels = 0;
};

// Deliberately exhaustive O(width * height * events) oracle.
// Events are considered in vector order; strict-less-than replacement
// preserves the first event on an exact arrival-time tie.
Result solve(int width, int height,
             const std::vector<GrainEvent>& events,
             double observation_time);
}
