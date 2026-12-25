#include "TilePruningTestSupport.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <vector>

using tile_pruning_test::ArrivalSummary;
using tile_pruning_test::Grain;
using tile_pruning_test::Tile;

namespace
{
int failures = 0;

void check(bool condition, const std::string& message)
{
    if (!condition)
    {
        ++failures;
        std::cerr << "[FAIL] " << message << '\n';
    }
}

double exhaustive_minimum(const Grain& grain, const Tile& tile)
{
    double minimum = std::numeric_limits<double>::infinity();
    for (int y = tile.y0; y <= tile.y1; ++y)
    {
        const double dy = static_cast<double>(y) + 0.5 - grain.y;
        const double dySquared = dy * dy;
        for (int x = tile.x0; x <= tile.x1; ++x)
        {
            const double dx = static_cast<double>(x) + 0.5 - grain.x;
            const double distanceSquared = dx * dx + dySquared;
            const double arrival = grain.birth +
                std::sqrt(distanceSquared) / grain.velocity;
            minimum = std::min(minimum, arrival);
        }
    }
    return minimum;
}

void check_bound_against_exhaustive_pixels()
{
    std::mt19937_64 random(0xA17E5EEDULL);
    std::uniform_real_distribution<double> xDistribution(-3.0, 19.0);
    std::uniform_real_distribution<double> yDistribution(-3.0, 17.0);
    std::uniform_real_distribution<double> birthDistribution(0.0, 3.0);
    std::uniform_real_distribution<double> velocityDistribution(0.1, 20.0);

    std::vector<double> specialCoordinates = {
        -0.5, -0.499999999999, 0.0, 0.499999999999,
        0.5, 0.500000000001, 1.5, 3.5, 7.5, 15.5, 19.5
    };

    std::size_t cases = 0;
    for (int width = 1; width <= 17; ++width)
    {
        for (int height = 1; height <= 13; ++height)
        {
            for (int tileY = 0; tileY < height; tileY += 4)
            {
                for (int tileX = 0; tileX < width; tileX += 5)
                {
                    const Tile tile{tileX, tileY,
                        std::min(width - 1, tileX + 4),
                        std::min(height - 1, tileY + 3)};

                    for (int sample = 0; sample < 80; ++sample)
                    {
                        Grain grain{
                            sample < static_cast<int>(specialCoordinates.size())
                                ? specialCoordinates[static_cast<std::size_t>(sample)]
                                : xDistribution(random),
                            sample < static_cast<int>(specialCoordinates.size())
                                ? specialCoordinates[static_cast<std::size_t>(
                                    (sample * 3) % specialCoordinates.size())]
                                : yDistribution(random),
                            birthDistribution(random),
                            velocityDistribution(random)
                        };
                        const double actual = tile_pruning_test::minimum_arrival(grain, tile);
                        const double expected = exhaustive_minimum(grain, tile);
                        check(actual == expected,
                              "tile lower bound equals exhaustive minimum for discrete pixel centres");
                        ++cases;
                    }
                }
            }
        }
    }

    std::cerr << "[INFO] exhaustive tile-bound cases: " << cases << '\n';
}

void check_bound_rejects_invalid_inputs()
{
    bool threw = false;
    try { (void)tile_pruning_test::minimum_arrival({1.0, 1.0, 0.0, 0.0}, {0, 0, 1, 1}); }
    catch (const std::invalid_argument&) { threw = true; }
    check(threw, "tile bound rejects non-positive velocity");

    threw = false;
    try { (void)tile_pruning_test::minimum_arrival({1.0, 1.0, 0.0, 1.0}, {2, 0, 1, 1}); }
    catch (const std::invalid_argument&) { threw = true; }
    check(threw, "tile bound rejects inverted tile");
}

void check_partial_and_full_tile_summary()
{
    ArrivalSummary summary(5, 3, 4, 2);
    check(summary.tiles_x() == 2 && summary.tiles_y() == 2,
          "summary creates clipped edge tiles");
    check(summary.untransformed_count(0, 0) == 8,
          "full tile starts entirely untransformed");
    check(summary.untransformed_count(1, 1) == 1,
          "bottom-right clipped tile has one pixel");

    // A single infinite pixel prevents pruning, even if all other pixels have
    // very large finite arrivals.
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 4; ++x)
            if (!(x == 3 && y == 1))
                summary.update(x, y, 10.0 + x + y);

    check(summary.untransformed_count(0, 0) == 1,
          "partial tile tracks its final untransformed pixel");
    check(!summary.can_skip(0, 0, 1000.0),
          "partially transformed tile cannot be skipped");

    summary.update(3, 1, 1.0);
    check(summary.untransformed_count(0, 0) == 0,
          "tile becomes fully transformed");
    check(summary.maximum_dirty(0, 0),
          "transition to fully transformed invalidates maximum");
    check(summary.can_skip(0, 0, 20.0),
          "fully transformed tile can be skipped when candidate minimum exceeds maximum");
    check(!summary.maximum_dirty(0, 0),
          "maximum recomputes lazily before pruning");
    check(summary.direct_maximum(0, 0) == 13.0,
          "recomputed maximum matches direct scan");
    check(!summary.can_skip(0, 0, 12.0),
          "candidate minimum below tile maximum cannot skip");
    check(summary.can_skip(0, 0, 13.0),
          "equality is safe for strict less-than replacement");
}

void check_maximum_replacement_and_lazy_recompute()
{
    ArrivalSummary summary(3, 2, 3, 2);
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 3; ++x)
            summary.update(x, y, 10.0 + x + y);

    check(summary.can_skip(0, 0, 20.0), "initial fully transformed maximum is usable");
    check(!summary.maximum_dirty(0, 0), "initial maximum is clean after query");

    summary.update(2, 1, 2.0); // Replace the old maximum.
    check(summary.maximum_dirty(0, 0),
          "replacing the cached maximum marks it dirty");
    check(summary.can_skip(0, 0, 12.0),
          "lazy recomputation exposes the new maximum");
    check(summary.direct_maximum(0, 0) == 12.0,
          "maximum after replacement matches direct scan");

    summary.update(0, 0, 1.0); // Not the maximum, so cache remains valid.
    check(!summary.maximum_dirty(0, 0),
          "replacing a value below the maximum leaves a clean maximum valid");
    check(summary.can_skip(0, 0, 12.0),
          "unchanged maximum remains usable after lower-value replacement");
}

void check_reset_restores_all_untransformed_state()
{
    ArrivalSummary summary(5, 3, 4, 2);
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 5; ++x)
            summary.update(x, y, 1.0 + x + y);

    (void)summary.can_skip(0, 0, 100.0);
    summary.reset();

    check(summary.untransformed_count(0, 0) == 8,
          "reset restores first tile untransformed count");
    check(summary.untransformed_count(1, 1) == 1,
          "reset restores clipped tile untransformed count");
    check(!summary.maximum_dirty(0, 0),
          "reset clears dirty maximum state");
    check(!summary.can_skip(0, 0, 1000.0),
          "reset tile cannot be skipped while pixels are untransformed");
    check(std::isinf(summary.arrival(4, 2)),
          "reset restores infinite pixel arrivals");
}

void check_random_summary_updates_against_direct_scan()
{
    constexpr int width = 19;
    constexpr int height = 14;
    constexpr int tileWidth = 8;
    constexpr int tileHeight = 6;
    ArrivalSummary summary(width, height, tileWidth, tileHeight);
    std::mt19937 random(0x51A7U);
    std::uniform_real_distribution<double> arrivalDistribution(0.0, 100.0);

    std::vector<std::pair<int, int>> pixels;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            pixels.emplace_back(x, y);
    std::shuffle(pixels.begin(), pixels.end(), random);

    double nextArrival = 1000.0;
    for (const auto& pixel : pixels)
    {
        // Descending values make every update a strict improvement even
        // though pixels are visited in a random order.
        nextArrival = std::min(nextArrival - 0.001, arrivalDistribution(random));
        summary.update(pixel.first, pixel.second, nextArrival);

        for (int ty = 0; ty < summary.tiles_y(); ++ty)
        {
            for (int tx = 0; tx < summary.tiles_x(); ++tx)
            {
                const std::size_t expectedUntransformed =
                    static_cast<std::size_t>(
                        std::min(width, (tx + 1) * tileWidth) - tx * tileWidth) *
                    static_cast<std::size_t>(
                        std::min(height, (ty + 1) * tileHeight) - ty * tileHeight);
                std::size_t actualUntransformed = 0;
                for (int y = ty * tileHeight; y < std::min(height, (ty + 1) * tileHeight); ++y)
                    for (int x = tx * tileWidth; x < std::min(width, (tx + 1) * tileWidth); ++x)
                        if (std::isinf(summary.arrival(x, y)))
                            ++actualUntransformed;

                check(summary.untransformed_count(tx, ty) == actualUntransformed,
                      "summary untransformed count matches direct scan");
                check(summary.untransformed_count(tx, ty) <= expectedUntransformed,
                      "summary untransformed count stays within clipped tile area");

                if (actualUntransformed == 0)
                {
                    const double candidate = summary.direct_maximum(tx, ty);
                    check(summary.can_skip(tx, ty, candidate),
                          "candidate equal to direct tile maximum is safely skippable");
                    check(summary.direct_maximum(tx, ty) >= candidate,
                          "direct maximum remains stable after summary query");
                }
                else
                {
                    check(!summary.can_skip(tx, ty, 1.0e9),
                          "random partially transformed tile is never skippable");
                }
            }
        }
    }
}

} // namespace

int main()
{
    std::cerr << "[RUN] discrete tile lower bound" << '\n';
    check_bound_against_exhaustive_pixels();
    check_bound_rejects_invalid_inputs();

    std::cerr << "[RUN] tile summary transitions and invalidation" << '\n';
    check_partial_and_full_tile_summary();
    check_maximum_replacement_and_lazy_recompute();
    check_reset_restores_all_untransformed_state();
    check_random_summary_updates_against_direct_scan();

    if (failures != 0)
    {
        std::cerr << failures << " assertion(s) failed.\n";
        return EXIT_FAILURE;
    }

    std::cout << "All conservative tile-pruning support tests passed.\n";
    return EXIT_SUCCESS;
}
