#pragma once

#include "TilePruningTestSupport.h"
#include "../reference/ReferenceSolver.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace tile_pruning_prototype
{
struct Result
{
    std::vector<int> owner;
    std::vector<double> arrival;
    std::size_t tiles_considered = 0;
    std::size_t tiles_skipped_unreached = 0;
    std::size_t tiles_skipped_dominated = 0;
    std::size_t pixel_candidates = 0;
    std::size_t ownership_updates = 0;
};

inline Result solve(int width, int height,
                    const std::vector<reference::GrainEvent>& grains,
                    double observation_time,
                    int tile_width, int tile_height)
{
    if (width <= 0 || height <= 0 || tile_width <= 0 || tile_height <= 0 ||
        !std::isfinite(observation_time) || observation_time < 0.0)
        return {};

    using tile_pruning_test::ArrivalSummary;
    using tile_pruning_test::Grain;
    using tile_pruning_test::Tile;

    Result result;
    const std::size_t area = static_cast<std::size_t>(width) *
                             static_cast<std::size_t>(height);
    result.owner.assign(area, -1);
    result.arrival.assign(area, std::numeric_limits<double>::infinity());
    ArrivalSummary summaries(width, height, tile_width, tile_height);

    const int tiles_x = summaries.tiles_x();
    const int tiles_y = summaries.tiles_y();

    for (std::size_t grain_id = 0; grain_id < grains.size(); ++grain_id)
    {
        const auto& event = grains[grain_id];
        if (!std::isfinite(event.x) || !std::isfinite(event.y) ||
            !std::isfinite(event.birth) || !std::isfinite(event.velocity) ||
            event.velocity <= 0.0 || event.birth > observation_time)
            continue;

        const Grain grain{event.x, event.y, event.birth, event.velocity};

        for (int ty = 0; ty < tiles_y; ++ty)
        {
            for (int tx = 0; tx < tiles_x; ++tx)
            {
                ++result.tiles_considered;
                const int x0 = tx * tile_width;
                const int y0 = ty * tile_height;
                const int x1 = std::min(width - 1, x0 + tile_width - 1);
                const int y1 = std::min(height - 1, y0 + tile_height - 1);
                const Tile tile{x0, y0, x1, y1};

                const double lower_bound =
                    tile_pruning_test::minimum_arrival(grain, tile);
                if (lower_bound > observation_time)
                {
                    ++result.tiles_skipped_unreached;
                    continue;
                }

                if (summaries.can_skip(tx, ty, lower_bound))
                {
                    ++result.tiles_skipped_dominated;
                    continue;
                }

                for (int y = y0; y <= y1; ++y)
                {
                    const double dy = static_cast<double>(y) + 0.5 - grain.y;
                    const double dy_squared = dy * dy;
                    for (int x = x0; x <= x1; ++x)
                    {
                        ++result.pixel_candidates;
                        const double dx = static_cast<double>(x) + 0.5 - grain.x;
                        const double distance_squared = dx * dx + dy_squared;
                        const double arrival =
                            grain.birth + std::sqrt(distance_squared) / grain.velocity;
                        if (arrival > observation_time)
                            continue;

                        const std::size_t pixel =
                            static_cast<std::size_t>(y) * width + x;
                        if (arrival < result.arrival[pixel])
                        {
                            summaries.update(x, y, arrival);
                            result.arrival[pixel] = arrival;
                            result.owner[pixel] = static_cast<int>(grain_id);
                            ++result.ownership_updates;
                        }
                    }
                }
            }
        }
    }

    return result;
}
} // namespace tile_pruning_prototype
