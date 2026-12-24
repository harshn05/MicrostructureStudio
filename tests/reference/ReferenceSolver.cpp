#include "ReferenceSolver.h"

#include <cmath>
#include <cstddef>
#include <limits>

namespace reference
{
Result solve(int width, int height,
             const std::vector<GrainEvent>& events,
             double observation_time)
{
    Result result;
    result.width = width;
    result.height = height;

    if (width <= 0 || height <= 0 ||
        !std::isfinite(observation_time) || observation_time < 0.0)
        return result;

    result.pixels.resize(static_cast<std::size_t>(width) *
                         static_cast<std::size_t>(height));

    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const double px = static_cast<double>(x) + 0.5;
            const double py = static_cast<double>(y) + 0.5;
            PixelState state;
            double best = std::numeric_limits<double>::infinity();

            for (std::size_t event_id = 0; event_id < events.size(); ++event_id)
            {
                const auto& event = events[event_id];
                if (!std::isfinite(event.x) || !std::isfinite(event.y) ||
                    !std::isfinite(event.birth) ||
                    !std::isfinite(event.velocity) ||
                    event.velocity <= 0.0 || event.birth > observation_time)
                    continue;

                const double dx = px - event.x;
                const double dy = py - event.y;
                const double arrival = event.birth +
                    std::sqrt(dx * dx + dy * dy) / event.velocity;

                if (arrival <= observation_time && arrival < best)
                {
                    best = arrival;
                    state.owner = static_cast<int>(event_id);
                    state.arrival = arrival;
                }
            }

            if (state.owner >= 0)
                ++result.transformed_pixels;

            result.pixels[static_cast<std::size_t>(y) * width + x] = state;
        }
    }

    return result;
}
}
