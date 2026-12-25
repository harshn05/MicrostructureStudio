#include "TilePruningPrototype.h"
#include "../reference/ReferenceSolver.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <string>
#include <vector>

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

void compare_exact(const std::string& label, int width, int height,
                   const std::vector<reference::GrainEvent>& events,
                   double observation_time, int tile_size)
{
    const auto expected = reference::solve(width, height, events, observation_time);
    const auto actual = tile_pruning_prototype::solve(
        width, height, events, observation_time, tile_size, tile_size);

    check(actual.owner.size() == expected.pixels.size(),
          label + ": owner array size");
    if (actual.owner.size() != expected.pixels.size())
        return;

    for (std::size_t i = 0; i < expected.pixels.size(); ++i)
    {
        check(actual.owner[i] == expected.pixels[i].owner,
              label + ": exact owner mismatch at pixel " + std::to_string(i));
        if (expected.pixels[i].owner >= 0)
            check(actual.arrival[i] == expected.pixels[i].arrival,
                  label + ": exact arrival mismatch at pixel " + std::to_string(i));
        else
            check(std::isinf(actual.arrival[i]),
                  label + ": untransformed arrival must remain infinite");
    }
}

std::vector<reference::GrainEvent> make_workload(int width, int height,
                                                 int grain_count, unsigned seed)
{
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> x(-0.25, width + 0.25);
    std::uniform_real_distribution<double> y(-0.25, height + 0.25);
    std::uniform_real_distribution<double> birth(0.0, 0.25);
    std::uniform_real_distribution<double> velocity(12.0, 65.0);
    std::vector<reference::GrainEvent> events;
    events.reserve(static_cast<std::size_t>(grain_count));
    for (int i = 0; i < grain_count; ++i)
        events.push_back({x(rng), y(rng), birth(rng), velocity(rng)});
    return events;
}

void correctness_matrix()
{
    const std::vector<reference::GrainEvent> adversarial = {
        {0.5, 0.5, 0.0, 0.2},
        {3.499999999, 2.5, 0.0, 1.0},
        {5.5, 2.500000001, 0.25, 1.5},
        {7.999, 5.999, 0.1, 2.0},
        {-0.25, 3.125, 0.0, 1.25},
        {9.25, 1.75, 0.35, 0.9},
        {4.5, 4.5, 3.0, 10.0} // future grain
    };

    for (const int tile_size : {8, 16, 32})
    {
        compare_exact("adversarial/clipped/subpixel", 19, 14,
                      adversarial, 2.25, tile_size);
        compare_exact("exact tie", 17, 13,
                      {{1.5, 1.5, 0.0, 1.0},
                       {3.5, 1.5, 0.0, 1.0}},
                      3.0, tile_size);
        compare_exact("partial coverage", 31, 23,
                      {{15.5, 11.5, 0.0, 0.35},
                       {2.25, 20.75, 0.1, 0.55}},
                      0.8, tile_size);
        for (unsigned seed = 0; seed < 12; ++seed)
        {
            const auto events = make_workload(37, 29, 24, 0x2C000U + seed);
            compare_exact("random seed " + std::to_string(seed),
                          37, 29, events, 1.1, tile_size);
        }
    }
}

void benchmark_matrix()
{
    std::cout << "tile_size,width,height,grains,reference_ms,prototype_ms,"
                 "tiles_considered,tiles_skipped_unreached,tiles_skipped_dominated,"
                 "pixel_candidates,ownership_updates,exact_equivalence\n";

    for (const int size : {256, 512, 1024})
    {
        for (const int grains : {16, 64, 256})
        {
            const auto events = make_workload(size, size, grains,
                static_cast<unsigned>(0x51A700 + size + grains));
            const auto reference_start = std::chrono::steady_clock::now();
            const auto expected = reference::solve(size, size, events, 1.0);
            const auto reference_end = std::chrono::steady_clock::now();
            const double reference_ms =
                std::chrono::duration<double, std::milli>(
                    reference_end - reference_start).count();

            for (const int tile_size : {8, 16, 32})
            {
                const auto start = std::chrono::steady_clock::now();
                const auto actual = tile_pruning_prototype::solve(
                    size, size, events, 1.0, tile_size, tile_size);
                const auto end = std::chrono::steady_clock::now();
                const double prototype_ms =
                    std::chrono::duration<double, std::milli>(end - start).count();

                bool equivalent = actual.owner.size() == expected.pixels.size();
                if (equivalent)
                {
                    for (std::size_t i = 0; i < actual.owner.size(); ++i)
                    {
                        if (actual.owner[i] != expected.pixels[i].owner ||
                            (actual.owner[i] >= 0 &&
                             actual.arrival[i] != expected.pixels[i].arrival))
                        {
                            equivalent = false;
                            break;
                        }
                    }
                }

                std::cout << tile_size << ',' << size << ',' << size << ','
                          << grains << ',' << reference_ms << ',' << prototype_ms
                          << ',' << actual.tiles_considered
                          << ',' << actual.tiles_skipped_unreached
                          << ',' << actual.tiles_skipped_dominated
                          << ',' << actual.pixel_candidates
                          << ',' << actual.ownership_updates << ','
                          << (equivalent ? "true" : "false") << '\n';
                if (!equivalent)
                    ++failures;
            }
        }
    }
}
} // namespace

int main()
{
    std::cerr << "[RUN] exact prototype/reference equivalence\n";
    correctness_matrix();
    if (failures == 0)
    {
        std::cerr << "[RUN] exploratory tile-size benchmark (single sample)\n";
        benchmark_matrix();
    }
    if (failures != 0)
    {
        std::cerr << failures << " assertion(s) failed.\n";
        return 1;
    }
    std::cout << "All tile-pruning prototype equivalence checks passed.\n";
    return 0;
}
