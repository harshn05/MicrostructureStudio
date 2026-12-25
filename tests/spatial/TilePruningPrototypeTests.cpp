#include "TilePruningPrototype.h"
#include "../reference/ReferenceSolver.h"
#include "../../native/MicrostructureCore.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
int failures = 0;
constexpr int warmup_runs = 2;
constexpr int measured_runs = 7;
constexpr double observation_time = 1.0;
constexpr double step_interval = 0.25;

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
                   double time, int tile_size)
{
    const auto expected = reference::solve(width, height, events, time);
    const auto actual = tile_pruning_prototype::solve(
        width, height, events, time, tile_size, tile_size);

    check(actual.owner.size() == expected.pixels.size(), label + ": owner size");
    if (actual.owner.size() != expected.pixels.size())
        return;

    for (std::size_t i = 0; i < expected.pixels.size(); ++i)
    {
        check(actual.owner[i] == expected.pixels[i].owner,
              label + ": owner mismatch at pixel " + std::to_string(i));
        check(actual.arrival[i] == expected.pixels[i].arrival,
              label + ": arrival mismatch at pixel " + std::to_string(i));
    }
}

std::vector<reference::GrainEvent> make_workload(int width, int height,
                                                 int count, unsigned seed)
{
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> x(-0.25, width + 0.25);
    std::uniform_real_distribution<double> y(-0.25, height + 0.25);
    std::uniform_real_distribution<double> birth(0.0, 0.25);
    std::uniform_real_distribution<double> velocity(12.0, 65.0);
    std::vector<reference::GrainEvent> events;
    events.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i)
        events.push_back({x(rng), y(rng), birth(rng), velocity(rng)});
    return events;
}

struct ProductionResult
{
    std::vector<int> owner;
    std::vector<double> arrival;
    double elapsed_ms = 0.0;
};

tile_pruning_prototype::Result run_prototype_steps(
    int width, int height,
    const std::vector<reference::GrainEvent>& events, int tile)
{
    tile_pruning_prototype::Result result;
    // Match the production benchmark's four 0.25-second simulation steps.
    // This intentionally rebuilds the prototype summary per observation;
    // it is conservative about prototype cost until a persistent-state
    // incremental implementation is separately designed and validated.
    for (int step = 1; step <= 4; ++step)
        result = tile_pruning_prototype::solve(
            width, height, events, step * step_interval, tile, tile);
    return result;
}

ProductionResult run_production(int width, int height,
                                const std::vector<reference::GrainEvent>& events)
{
    MS_Simulation simulation = ms_create(width, height, 0x2C2026U);
    if (!simulation)
        throw std::runtime_error("ms_create failed");

    ms_set_parameters(simulation, 0.0, 1.0, 1.0);
    for (const auto& event : events)
    {
        if (ms_test_add_grain(simulation, event.x, event.y,
                              event.birth, event.velocity) < 0)
        {
            ms_destroy(simulation);
            throw std::runtime_error("ms_test_add_grain failed");
        }
    }

    const auto start = std::chrono::steady_clock::now();
    for (int step = 0; step < 4; ++step)
        ms_step(simulation, step_interval);
    const auto end = std::chrono::steady_clock::now();

    ProductionResult result;
    result.elapsed_ms = std::chrono::duration<double, std::milli>(end - start).count();
    const std::size_t area = static_cast<std::size_t>(width) * height;
    result.owner.resize(area);
    result.arrival.resize(area);
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const std::size_t i = static_cast<std::size_t>(y) * width + x;
            result.owner[i] = ms_test_get_owner(simulation, x, y);
            result.arrival[i] = ms_test_get_arrival(simulation, x, y);
        }
    }
    ms_destroy(simulation);
    return result;
}

double median(std::vector<double> values)
{
    std::sort(values.begin(), values.end());
    const std::size_t middle = values.size() / 2;
    return values.size() % 2 ? values[middle]
                             : (values[middle - 1] + values[middle]) * 0.5;
}

struct TimingSummary
{
    double median_ms;
    double minimum_ms;
    double maximum_ms;
    double mad_ms;
};

TimingSummary summarize(const std::vector<double>& samples)
{
    const double med = median(samples);
    std::vector<double> deviations;
    deviations.reserve(samples.size());
    for (double sample : samples)
        deviations.push_back(std::abs(sample - med));
    return {med, *std::min_element(samples.begin(), samples.end()),
            *std::max_element(samples.begin(), samples.end()), median(deviations)};
}

bool equivalent(const ProductionResult& production,
                const tile_pruning_prototype::Result& prototype)
{
    if (production.owner != prototype.owner ||
        production.arrival.size() != prototype.arrival.size())
        return false;
    for (std::size_t i = 0; i < production.arrival.size(); ++i)
        if (production.arrival[i] != prototype.arrival[i])
            return false;
    return true;
}

void correctness_matrix()
{
    const std::vector<reference::GrainEvent> adversarial = {
        {0.5, 0.5, 0.0, 0.2},
        {3.499999999, 2.5, 0.0, 1.0},
        {5.5, 2.500000001, 0.25, 1.5},
        {7.999, 5.999, 0.1, 2.0},
        {-0.25, 3.125, 0.0, 1.25},
        {9.25, 1.75, 0.35, 0.9}
    };
    for (int tile : {8, 16, 32})
    {
        compare_exact("adversarial", 19, 14, adversarial, 2.25, tile);
        compare_exact("tie", 17, 13,
                      {{1.5, 1.5, 0.0, 1.0}, {3.5, 1.5, 0.0, 1.0}},
                      3.0, tile);
        for (unsigned seed = 0; seed < 12; ++seed)
            compare_exact("random " + std::to_string(seed), 37, 29,
                          make_workload(37, 29, 24, 0x2C000U + seed),
                          1.0, tile);
    }
}

void benchmark_matrix()
{
    std::cout << "width,height,grains,tile_size,production_median_ms,"
                 "production_min_ms,production_max_ms,production_mad_ms,"
                 "prototype_median_ms,prototype_min_ms,prototype_max_ms,"
                 "prototype_mad_ms,speedup,exact_equivalence\n";

    for (int size : {256, 512, 1024})
    {
        for (int count : {16, 64, 256})
        {
            const auto events = make_workload(size, size, count,
                static_cast<unsigned>(0x51A700 + size + count));

            // Validate the actual production implementation against the
            // independent exhaustive oracle before collecting timings.
            const auto oracle = reference::solve(size, size, events, observation_time);
            const auto production_check = run_production(size, size, events);
            bool production_matches_oracle =
                production_check.owner.size() == oracle.pixels.size();
            if (production_matches_oracle)
            {
                for (std::size_t i = 0; i < oracle.pixels.size(); ++i)
                {
                    if (production_check.owner[i] != oracle.pixels[i].owner ||
                        production_check.arrival[i] != oracle.pixels[i].arrival)
                    {
                        production_matches_oracle = false;
                        break;
                    }
                }
            }
            check(production_matches_oracle,
                  "production/reference mismatch at " + std::to_string(size) +
                  " / " + std::to_string(count));
            if (!production_matches_oracle)
                continue;

            for (int tile : {8, 16, 32})
            {
                const auto prototype_check = run_prototype_steps(size, size, events, tile);
                ProductionResult production_reference = production_check;
                check(equivalent(production_reference, prototype_check),
                      "prototype/production mismatch at " + std::to_string(size) +
                      " / " + std::to_string(count) + " / tile " +
                      std::to_string(tile));

                for (int i = 0; i < warmup_runs; ++i)
                {
                    (void)run_production(size, size, events);
                    (void)run_prototype_steps(size, size, events, tile);
                }

                std::vector<double> production_samples;
                std::vector<double> prototype_samples;
                for (int run = 0; run < measured_runs; ++run)
                {
                    // Alternate order to reduce systematic thermal/order bias.
                    if (run % 2 == 0)
                    {
                        production_samples.push_back(
                            run_production(size, size, events).elapsed_ms);
                        const auto start = std::chrono::steady_clock::now();
                        (void)run_prototype_steps(size, size, events, tile);
                        const auto end = std::chrono::steady_clock::now();
                        prototype_samples.push_back(
                            std::chrono::duration<double, std::milli>(end - start).count());
                    }
                    else
                    {
                        const auto start = std::chrono::steady_clock::now();
                        (void)run_prototype_steps(size, size, events, tile);
                        const auto end = std::chrono::steady_clock::now();
                        prototype_samples.push_back(
                            std::chrono::duration<double, std::milli>(end - start).count());
                        production_samples.push_back(
                            run_production(size, size, events).elapsed_ms);
                    }
                }

                const auto p = summarize(production_samples);
                const auto t = summarize(prototype_samples);
                const double speedup = p.median_ms / t.median_ms;
                std::cout << size << ',' << size << ',' << count << ',' << tile << ','
                          << p.median_ms << ',' << p.minimum_ms << ',' << p.maximum_ms
                          << ',' << p.mad_ms << ',' << t.median_ms << ','
                          << t.minimum_ms << ',' << t.maximum_ms << ',' << t.mad_ms
                          << ',' << speedup << ",true\n";
            }
        }
    }
}
} // namespace

int main()
{
    try
    {
        std::cerr << "[RUN] prototype/reference correctness matrix\n";
        correctness_matrix();
        if (failures == 0)
        {
            std::cerr << "[RUN] production/reference and prototype/production comparisons\n";
            std::cerr << "[RUN] repeated benchmark: " << warmup_runs
                      << " warmups, " << measured_runs << " measured runs\n";
            benchmark_matrix();
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] " << error.what() << '\n';
        return 2;
    }

    if (failures != 0)
    {
        std::cerr << failures << " assertion(s) failed.\n";
        return 1;
    }
    std::cout << "All production/prototype exact-equivalence checks passed.\n";
    return 0;
}
