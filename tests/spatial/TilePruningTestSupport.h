#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace tile_pruning_test
{

struct Grain
{
    double x;
    double y;
    double birth;
    double velocity;
};

struct Tile
{
    int x0;
    int y0;
    int x1;
    int y1;
};

// Returns the minimum production-formula arrival over the discrete pixel
// centres in an inclusive tile. This is test support only; it is not called
// by the production solver.
inline double minimum_arrival(const Grain& grain, const Tile& tile)
{
    if (tile.x0 < 0 || tile.y0 < 0 || tile.x1 < tile.x0 || tile.y1 < tile.y0 ||
        !std::isfinite(grain.x) || !std::isfinite(grain.y) ||
        !std::isfinite(grain.birth) || !std::isfinite(grain.velocity) ||
        grain.velocity <= 0.0)
        throw std::invalid_argument("invalid grain or tile");

    const auto nearest_indices = [](double coordinate, int low, int high)
    {
        const double pixelCoordinate = coordinate - 0.5;
        const double lower = std::floor(pixelCoordinate);
        const double upper = std::ceil(pixelCoordinate);
        const int a = static_cast<int>(std::clamp(lower,
            static_cast<double>(low), static_cast<double>(high)));
        const int b = static_cast<int>(std::clamp(upper,
            static_cast<double>(low), static_cast<double>(high)));
        return std::pair<int, int>{a, b};
    };

    const auto xs = nearest_indices(grain.x, tile.x0, tile.x1);
    const auto ys = nearest_indices(grain.y, tile.y0, tile.y1);

    double minimumDistanceSquared = std::numeric_limits<double>::infinity();
    for (const int y : {ys.first, ys.second})
    {
        const double dy = static_cast<double>(y) + 0.5 - grain.y;
        const double dySquared = dy * dy;
        for (const int x : {xs.first, xs.second})
        {
            const double dx = static_cast<double>(x) + 0.5 - grain.x;
            const double distanceSquared = dx * dx + dySquared;
            minimumDistanceSquared = std::min(minimumDistanceSquared, distanceSquared);
        }
    }

    return grain.birth + std::sqrt(minimumDistanceSquared) / grain.velocity;
}

// Independent model of the proposed lazy tile summary. The authoritative
// arrivals are retained here so tests can compare every summary query with a
// direct scan. This class is not linked into the production library.
class ArrivalSummary
{
public:
    ArrivalSummary(int width, int height, int tileWidth, int tileHeight)
        : width_(width), height_(height), tileWidth_(tileWidth), tileHeight_(tileHeight),
          arrivals_(checked_area(width, height),
                    std::numeric_limits<double>::infinity()),
          tilesX_(checked_tile_count(width, tileWidth)),
          tilesY_(checked_tile_count(height, tileHeight)),
          summaries_(checked_area(tilesX_, tilesY_))
    {
        if (width <= 0 || height <= 0 || tileWidth <= 0 || tileHeight <= 0)
            throw std::invalid_argument("dimensions and tile sizes must be positive");

        for (int ty = 0; ty < tilesY_; ++ty)
        {
            for (int tx = 0; tx < tilesX_; ++tx)
            {
                auto& summary = summaries_[tile_index(tx, ty)];
                summary.untransformed = tile_pixel_count(tx, ty);
            }
        }
    }

    void reset()
    {
        std::fill(arrivals_.begin(), arrivals_.end(),
                  std::numeric_limits<double>::infinity());
        for (int ty = 0; ty < tilesY_; ++ty)
        {
            for (int tx = 0; tx < tilesX_; ++tx)
            {
                auto& summary = summaries_[tile_index(tx, ty)];
                summary.untransformed = tile_pixel_count(tx, ty);
                summary.maximum = -std::numeric_limits<double>::infinity();
                summary.maximumDirty = false;
            }
        }
    }

    // Mirrors a successful production update, which only writes a strictly
    // earlier finite arrival.
    void update(int x, int y, double newArrival)
    {
        if (x < 0 || x >= width_ || y < 0 || y >= height_ ||
            !std::isfinite(newArrival))
            throw std::invalid_argument("invalid pixel update");

        const std::size_t pixel = pixel_index(x, y);
        const double oldArrival = arrivals_[pixel];
        if (!(newArrival < oldArrival))
            throw std::invalid_argument("update must strictly improve arrival");

        auto& summary = summaries_[tile_index(x / tileWidth_, y / tileHeight_)];
        if (std::isinf(oldArrival))
        {
            --summary.untransformed;
            // The final pixel may have a value below an earlier finite value.
            // Recompute before the tile can be used for pruning.
            if (summary.untransformed == 0)
                summary.maximumDirty = true;
        }
        else if (!summary.maximumDirty && oldArrival == summary.maximum)
        {
            summary.maximumDirty = true;
        }

        arrivals_[pixel] = newArrival;
        if (summary.untransformed == 0 && !summary.maximumDirty &&
            newArrival > summary.maximum)
            summary.maximum = newArrival;
    }

    bool can_skip(int tx, int ty, double candidateMinimum)
    {
        auto& summary = summaries_.at(tile_index(tx, ty));
        if (!std::isfinite(candidateMinimum) || summary.untransformed != 0)
            return false;

        if (summary.maximumDirty)
        {
            summary.maximum = -std::numeric_limits<double>::infinity();
            const int x0 = tx * tileWidth_;
            const int y0 = ty * tileHeight_;
            const int x1 = std::min(width_, x0 + tileWidth_);
            const int y1 = std::min(height_, y0 + tileHeight_);
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x)
                    summary.maximum = std::max(summary.maximum, arrivals_[pixel_index(x, y)]);
            summary.maximumDirty = false;
        }

        return candidateMinimum >= summary.maximum;
    }

    double direct_maximum(int tx, int ty) const
    {
        const int x0 = tx * tileWidth_;
        const int y0 = ty * tileHeight_;
        const int x1 = std::min(width_, x0 + tileWidth_);
        const int y1 = std::min(height_, y0 + tileHeight_);
        double maximum = -std::numeric_limits<double>::infinity();
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x)
                maximum = std::max(maximum, arrivals_[pixel_index(x, y)]);
        return maximum;
    }

    std::size_t untransformed_count(int tx, int ty) const
    {
        return summaries_.at(tile_index(tx, ty)).untransformed;
    }

    bool maximum_dirty(int tx, int ty) const
    {
        return summaries_.at(tile_index(tx, ty)).maximumDirty;
    }

    double arrival(int x, int y) const
    {
        return arrivals_.at(pixel_index(x, y));
    }

    int tiles_x() const { return tilesX_; }
    int tiles_y() const { return tilesY_; }

private:
    struct Summary
    {
        std::size_t untransformed = 0;
        double maximum = -std::numeric_limits<double>::infinity();
        bool maximumDirty = false;
    };

    static int checked_tile_count(int extent, int tileExtent)
    {
        if (extent <= 0 || tileExtent <= 0)
            throw std::invalid_argument("dimensions and tile sizes must be positive");
        return 1 + (extent - 1) / tileExtent;
    }

    static std::size_t checked_area(int width, int height)
    {
        if (width <= 0 || height <= 0)
            throw std::invalid_argument("dimensions must be positive");
        return static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    }

    std::size_t pixel_index(int x, int y) const
    {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
               static_cast<std::size_t>(x);
    }

    std::size_t tile_index(int tx, int ty) const
    {
        if (tx < 0 || tx >= tilesX_ || ty < 0 || ty >= tilesY_)
            throw std::out_of_range("tile index out of range");
        return static_cast<std::size_t>(ty) * static_cast<std::size_t>(tilesX_) +
               static_cast<std::size_t>(tx);
    }

    std::size_t tile_pixel_count(int tx, int ty) const
    {
        const int x0 = tx * tileWidth_;
        const int y0 = ty * tileHeight_;
        const int x1 = std::min(width_, x0 + tileWidth_);
        const int y1 = std::min(height_, y0 + tileHeight_);
        return static_cast<std::size_t>(x1 - x0) *
               static_cast<std::size_t>(y1 - y0);
    }

    int width_;
    int height_;
    int tileWidth_;
    int tileHeight_;
    std::vector<double> arrivals_;
    int tilesX_;
    int tilesY_;
    std::vector<Summary> summaries_;
};

} // namespace tile_pruning_test
