#include "../reference/ReferenceSolver.h"
#include "../../native/MicrostructureCore.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <vector>
#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
#include <omp.h>
#endif

namespace
{
int failures = 0;

void check(bool condition, const std::string& message)
{
    if (!condition)
    {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
int actual_openmp_team_size()
{
    int teamSize = 0;
#pragma omp parallel
    {
#pragma omp single
        {
            teamSize = omp_get_num_threads();
        }
    }
    return teamSize;
}
#endif

void compare_case_once(const std::string& name, int width, int height,
                       const std::vector<reference::GrainEvent>& events,
                       double observation_time)
{
    MS_Simulation sim = ms_create(width, height, 1234);
    check(sim != nullptr, name + ": simulation allocation");
    if (!sim)
        return;

    ms_set_parameters(sim, 0.0, 1.0, 1.0);

    bool injected = true;
    for (const auto& event : events)
    {
        if (ms_test_add_grain(sim, event.x, event.y,
                              event.birth, event.velocity) < 0)
        {
            injected = false;
            break;
        }
    }
    check(injected, name + ": deterministic event injection");

    auto compare_current_state = [&](double currentTime, int stepIndex)
    {
        const std::string stepLabel = name + " [step=" +
            std::to_string(stepIndex) + ", time=" + std::to_string(currentTime) + "]";
        const auto expected = reference::solve(width, height, events, currentTime);
        int actual_transformed = 0;

        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                const std::size_t index = static_cast<std::size_t>(y) * width + x;
                const int actual_owner = ms_test_get_owner(sim, x, y);
                const double actual_arrival = ms_test_get_arrival(sim, x, y);
                const auto& reference_pixel = expected.pixels[index];

                check(actual_owner == reference_pixel.owner,
                      stepLabel + ": owner mismatch at (" + std::to_string(x) +
                      "," + std::to_string(y) + ")");

                if (reference_pixel.owner >= 0)
                {
#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
                    check(actual_arrival == reference_pixel.arrival,
                          stepLabel + ": exact arrival mismatch at (" + std::to_string(x) +
                          "," + std::to_string(y) + ")");
#endif
                    ++actual_transformed;
                    check(std::isfinite(actual_arrival) &&
                          std::abs(actual_arrival - reference_pixel.arrival) <= 1e-12,
                          stepLabel + ": arrival mismatch at (" + std::to_string(x) +
                          "," + std::to_string(y) + ")");
                }
                else
                {
                    check(std::isinf(actual_arrival),
                          stepLabel + ": untransformed pixel must retain infinite arrival");
                }
            }
        }

        check(actual_transformed == expected.transformed_pixels,
              stepLabel + ": transformed pixel count");
        check(ms_test_get_transformed_pixels(sim) == expected.transformed_pixels,
              stepLabel + ": historical transformed pixel count");
        const double expectedCoverage = static_cast<double>(expected.transformed_pixels) /
            static_cast<double>(width * height);
        check(ms_get_coverage(sim) == expectedCoverage,
              stepLabel + ": coverage");
    };

    double remaining = observation_time;
    int stepIndex = 0;
    while (remaining > 0.0)
    {
        const double interval = remaining > 0.25 ? 0.25 : remaining;
        ms_step(sim, interval);
        ++stepIndex;
        compare_current_state(ms_get_simulation_time(sim), stepIndex);
        remaining -= interval;
    }

    ms_destroy(sim);
}

void compare_case(const std::string& name, int width, int height,
                  const std::vector<reference::GrainEvent>& events,
                  double observation_time)
{
#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
    constexpr int threadCounts[] = {1, 2, 4, 8, 16};
    omp_set_dynamic(0);
    for (const int threadCount : threadCounts)
    {
        omp_set_num_threads(threadCount);
        check(actual_openmp_team_size() == threadCount,
              name + ": OpenMP runtime did not create the requested " +
                  std::to_string(threadCount) + "-thread team");
        compare_case_once(name + " [threads=" + std::to_string(threadCount) + "]",
                          width, height, events, observation_time);
    }
    omp_set_num_threads(1);
#else
    compare_case_once(name, width, height, events, observation_time);
#endif
}


void advance_partition(MS_Simulation sim, double interval, int count)
{
    for (int i = 0; i < count; ++i)
        ms_step(sim, interval);
}

void compare_generated_runs(const std::string& label, MS_Simulation a, MS_Simulation b,
                            int width, int height)
{
    check(ms_get_nucleus_count(a) == ms_get_nucleus_count(b),
          label + ": generated nucleus counts differ");
    check(ms_get_simulation_time(a) == ms_get_simulation_time(b),
          label + ": final simulation times differ");
    check(ms_get_coverage(a) == ms_get_coverage(b),
          label + ": coverage differs");

    const int stride = width * 4 + 7;
    const std::size_t bytes = static_cast<std::size_t>(stride) * height;
    std::vector<std::uint8_t> rgbaA(bytes, 0xA5);
    std::vector<std::uint8_t> rgbaB(bytes, 0xA5);
    ms_render_rgba(a, rgbaA.data(), stride);
    ms_render_rgba(b, rgbaB.data(), stride);
    check(rgbaA == rgbaB, label + ": rendered RGBA differs");

    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            check(ms_test_get_owner(a, x, y) == ms_test_get_owner(b, x, y),
                  label + ": pixel owner differs");
            const double arrivalA = ms_test_get_arrival(a, x, y);
            const double arrivalB = ms_test_get_arrival(b, x, y);
            check((std::isinf(arrivalA) && std::isinf(arrivalB)) ||
                  arrivalA == arrivalB,
                  label + ": pixel arrival differs");
        }
    }
}

#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
void check_parallel_stochastic_thread_determinism()
{
    constexpr int width = 32;
    constexpr int height = 28;
    constexpr std::uint32_t seed = 0x2D2026;
    constexpr double rate = 0.0008;
    constexpr int steps = 24;

    omp_set_dynamic(0);
    omp_set_num_threads(1);
    MS_Simulation serialThreadCount = ms_create(width, height, seed);
    check(serialThreadCount != nullptr,
          "parallel determinism: one-thread simulation allocation");
    if (!serialThreadCount)
        return;

    ms_set_parameters(serialThreadCount, rate, 15.0, 25.0);
    advance_partition(serialThreadCount, 0.25, steps);

    for (const int threadCount : {2, 4, 8, 16})
    {
        omp_set_num_threads(threadCount);
        check(actual_openmp_team_size() == threadCount,
              "parallel determinism: requested OpenMP team size was not created");
        MS_Simulation parallel = ms_create(width, height, seed);
        check(parallel != nullptr,
              "parallel determinism: multi-thread simulation allocation");
        if (!parallel)
            continue;

        ms_set_parameters(parallel, rate, 15.0, 25.0);
        advance_partition(parallel, 0.25, steps);
        compare_generated_runs(
            "parallel fixed-seed thread-count determinism [" +
                std::to_string(threadCount) + " threads]",
            serialThreadCount, parallel, width, height);
        ms_destroy(parallel);
    }

    ms_destroy(serialThreadCount);
    omp_set_num_threads(1);
}
#endif

void check_event_stream_is_partition_independent()
{
    constexpr int width = 24;
    constexpr int height = 20;
    constexpr std::uint32_t seed = 0x1234ABCD;
    MS_Simulation coarse = ms_create(width, height, seed);
    MS_Simulation fine = ms_create(width, height, seed);
    check(coarse && fine, "event stream: simulation allocation");
    if (!coarse || !fine)
    {
        ms_destroy(coarse);
        ms_destroy(fine);
        return;
    }

    ms_set_parameters(coarse, 0.001, 15.0, 25.0);
    ms_set_parameters(fine, 0.001, 15.0, 25.0);
    advance_partition(coarse, 0.25, 32);
    advance_partition(fine, 0.125, 64);
    compare_generated_runs("event stream coarse/fine", coarse, fine, width, height);

    // Reset must rewind both the RNG and pending-event clock.
    ms_reset(coarse, seed);
    ms_reset(fine, seed);
    check(ms_get_simulation_time(coarse) == 0.0 &&
          ms_get_nucleus_count(coarse) == 0 && ms_get_coverage(coarse) == 0.0,
          "reset must clear time, nuclei and coverage");
    ms_set_parameters(coarse, 0.001, 15.0, 25.0);
    ms_set_parameters(fine, 0.001, 15.0, 25.0);
    advance_partition(coarse, 0.25, 32);
    advance_partition(fine, 0.125, 64);
    compare_generated_runs("event stream reset replay", coarse, fine, width, height);

    ms_destroy(coarse);
    ms_destroy(fine);
}

void check_zero_rate_and_post_completion_clock()
{
    MS_Simulation sim = ms_create(20, 20, 77);
    check(sim != nullptr, "zero-rate: simulation allocation");
    if (!sim)
        return;

    // First transform the entire domain with nucleation disabled.
    ms_set_parameters(sim, 0.0, 1000.0, 1000.0);
    check(ms_test_add_grain(sim, 10.0, 10.0, 0.0, 1000000.0) == 0,
          "available-area: seed grain insertion");
    ms_step(sim, 0.25);
    check(ms_get_coverage(sim) == 1.0,
          "available-area: seed grain must fully transform the domain");

    // Once no available pixels remain, a positive intrinsic nucleation rate
    // must still produce zero accepted nuclei.
    ms_set_parameters(sim, 0.001, 1000.0, 1000.0);
    advance_partition(sim, 0.25, 80);
    check(ms_get_simulation_time(sim) == 20.25,
          "simulation clock must continue after full coverage");
    check(ms_get_nucleus_count(sim) == 1,
          "full transformed domain must reject all nucleation candidates");

    ms_destroy(sim);
}


void check_available_area_nucleation_intensity()
{
    // Validate the counting-process intensity across independent seeds.
    // The compensator is computed from the complete accepted grain history,
    // so secondary nuclei are included in A_available(t), not ignored.
    constexpr int width = 40;
    constexpr int height = 40;
    constexpr int runs = 512;
    constexpr double rate = 0.001;
    constexpr double duration = 2.0;
    constexpr double seedX = 20.0;
    constexpr double seedY = 20.0;
    constexpr double seedVelocity = 10.0;

    struct GrainRecord
    {
        double x;
        double y;
        double birth;
        double velocity;
    };

    double integratedAvailableAreaTotal = 0.0;
    std::uint64_t acceptedTotal = 0;

    for (int seed = 0; seed < runs; ++seed)
    {
        MS_Simulation sim = ms_create(width, height,
            static_cast<std::uint32_t>(0x51A7 + seed));
        check(sim != nullptr, "available-area intensity: simulation allocation");
        if (!sim)
            continue;

        ms_set_parameters(sim, 0.0, seedVelocity, seedVelocity);
        check(ms_test_add_grain(sim, seedX, seedY, 0.0, seedVelocity) == 0,
              "available-area intensity: deterministic seed insertion");

        ms_set_parameters(sim, rate, seedVelocity, seedVelocity);
        advance_partition(sim, 0.25, 8);

        const int nuclei = ms_get_nucleus_count(sim);
        check(nuclei >= 1,
              "available-area intensity: original grain must remain present");
        if (nuclei > 1)
            acceptedTotal += static_cast<std::uint64_t>(nuclei - 1);

        std::vector<GrainRecord> grains;
        grains.reserve(static_cast<std::size_t>(nuclei));
        for (int grainId = 0; grainId < nuclei; ++grainId)
        {
            GrainRecord grain{};
            check(ms_test_get_grain(sim, grainId, &grain.x, &grain.y,
                                    &grain.birth, &grain.velocity) == 1,
                  "available-area intensity: read accepted grain history");
            grains.push_back(grain);
        }

        // For each pixel, its first-arrival time is the minimum over every
        // accepted grain. Integrating min(first arrival, duration) over pixels
        // gives the exact available-pixel-time for this realised run.
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                const double px = static_cast<double>(x) + 0.5;
                const double py = static_cast<double>(y) + 0.5;
                double firstArrival = duration;
                for (const auto& grain : grains)
                {
                    const double dx = px - grain.x;
                    const double dy = py - grain.y;
                    const double arrival = grain.birth +
                        std::sqrt(dx * dx + dy * dy) / grain.velocity;
                    firstArrival = std::min(firstArrival, arrival);
                }
                integratedAvailableAreaTotal +=
                    std::clamp(firstArrival, 0.0, duration);
            }
        }

        ms_destroy(sim);
    }

    const double expectedTotal = rate * integratedAvailableAreaTotal;
    const double tolerance = 6.0 * std::sqrt(expectedTotal) + 2.0;
    check(std::abs(static_cast<double>(acceptedTotal) - expectedTotal) <= tolerance,
          "available-area intensity: multi-seed accepted count must match "
          "J times integrated available area from complete grain history");

    const double unthinnedTotal = rate * width * height * duration * runs;
    check(expectedTotal < unthinnedTotal * 0.8,
          "available-area intensity: test must exercise meaningful thinning");

    std::cerr << "[INFO] available-area intensity: observed " << acceptedTotal
              << ", expected " << expectedTotal
              << " across " << runs << " seeds" << std::endl;
}

void check_row_scan_bounds_match_reference()
{
    std::vector<reference::GrainEvent> events;
    // Exercise sub-pixel centres, domain edges, narrow radii and scanline
    // tangencies. The independent exhaustive oracle checks every pixel.
    events.push_back({0.5, 0.5, 0.0, 0.2});
    events.push_back({3.499999999, 2.5, 0.0, 1.0});
    events.push_back({5.5, 2.500000001, 0.25, 1.5});
    events.push_back({7.999, 5.999, 0.1, 2.0});
    events.push_back({-0.25, 3.125, 0.0, 1.25});
    events.push_back({9.25, 1.75, 0.35, 0.9});

    for (int i = 0; i < 24; ++i)
    {
        const double x = std::fmod(0.375 + i * 1.731, 10.0);
        const double y = std::fmod(0.625 + i * 2.117, 8.0);
        const double birth = (i % 5) * 0.11;
        const double velocity = 0.35 + (i % 7) * 0.29;
        events.push_back({x, y, birth, velocity});
    }

    compare_case("conservative row-scan bounds", 10, 8, events, 2.25);
}

void check_late_arrival_does_not_replace_earlier_arrival()
{
    MS_Simulation sim = ms_create(9, 5, 7);
    check(sim != nullptr, "replacement assertion: simulation allocation");
    if (!sim)
        return;

    ms_set_parameters(sim, 0.0, 1.0, 1.0);
    check(ms_test_add_grain(sim, 2.0, 2.0, 0.0, 0.5) == 0,
          "replacement assertion: slow grain injection");
    check(ms_test_add_grain(sim, 6.0, 2.0, 0.0, 2.0) == 1,
          "replacement assertion: fast grain injection");

    double remaining = 3.25;
    while (remaining > 0.0)
    {
        const double interval = remaining > 0.25 ? 0.25 : remaining;
        ms_step(sim, interval);
        remaining -= interval;
    }

    // Pixel centre (3.5, 2.5): the fast grain arrives first even though
    // the slow grain is processed first on every simulation step.
    check(ms_test_get_owner(sim, 3, 2) == 1,
          "replacement assertion: earliest arrival must own the pixel");

    ms_destroy(sim);
}


#ifdef MICROSTRUCTURECORE_PROFILE
void check_growth_profile_counters()
{
    MS_Simulation empty = ms_create(8, 8, 17);
    check(empty != nullptr, "growth profile: empty simulation allocation");
    if (!empty)
        return;

    ms_profile_reset(empty);
    ms_step(empty, 0.25);
    MS_ProfileMetrics metrics{};
    ms_profile_get(empty, &metrics);
    check(metrics.grains_visited == 0 &&
          metrics.grains_skipped_before_birth == 0 &&
          metrics.nonempty_bounding_boxes == 0 &&
          metrics.rows_visited == 0 &&
          metrics.rows_rejected_vertical == 0 &&
          metrics.rows_with_candidate_spans == 0 &&
          metrics.bounding_box_pixels == 0 &&
          metrics.row_scan_pixels == 0 &&
          metrics.annulus_pixels == 0 &&
          metrics.arrival_evaluations == 0 &&
          metrics.ownership_comparisons == 0 &&
          metrics.ownership_updates == 0,
          "growth profile: empty workload counters remain zero");
    ms_destroy(empty);

    MS_Simulation sim = ms_create(16, 12, 19);
    check(sim != nullptr, "growth profile: deterministic simulation allocation");
    if (!sim)
        return;

    ms_set_parameters(sim, 0.0, 1.0, 1.0);
    check(ms_test_add_grain(sim, 7.25, 5.75, 0.0, 2.0) == 0,
          "growth profile: deterministic grain insertion");
#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
    omp_set_num_threads(8);
#endif
    ms_profile_reset(sim);
    ms_step(sim, 0.25);
#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
    omp_set_num_threads(1);
#endif
    ms_profile_get(sim, &metrics);

    check(metrics.grains_visited == 1,
          "growth profile: visits the injected grain once");
    check(metrics.grains_skipped_before_birth == 0,
          "growth profile: active grain is not skipped");
    check(metrics.nonempty_bounding_boxes == 1,
          "growth profile: non-empty bounding box is counted");
    check(metrics.rows_visited > 0,
          "growth profile: bounding-box rows are counted");
    check(metrics.rows_rejected_vertical > 0,
          "growth profile: vertically rejected rows are counted");
    check(metrics.rows_with_candidate_spans > 0,
          "growth profile: non-empty row candidate spans are counted");
    check(metrics.bounding_box_pixels >= metrics.row_scan_pixels,
          "growth profile: row candidates do not exceed bounding-box area");
    check(metrics.row_scan_pixels >= metrics.annulus_pixels,
          "growth profile: exact-distance hits do not exceed row candidates");
    check(metrics.annulus_pixels >= metrics.arrival_evaluations,
          "growth profile: arrival evaluations do not exceed exact-distance hits");
    check(metrics.arrival_evaluations >= metrics.ownership_comparisons,
          "growth profile: ownership comparisons do not exceed arrival evaluations");
    check(metrics.ownership_comparisons >= metrics.ownership_updates,
          "growth profile: successful updates do not exceed ownership comparisons");
    check(metrics.grain_setup_nanoseconds > 0 &&
          metrics.growth_traversal_nanoseconds > 0,
          "growth profile: active stages accumulate timing");

#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
    const MS_ProfileMetrics parallelMetrics = metrics;
    MS_Simulation serialCounterSim = ms_create(16, 12, 19);
    check(serialCounterSim != nullptr,
          "growth profile: serial counter comparison allocation");
    if (serialCounterSim)
    {
        omp_set_num_threads(1);
        ms_set_parameters(serialCounterSim, 0.0, 1.0, 1.0);
        check(ms_test_add_grain(serialCounterSim, 7.25, 5.75, 0.0, 2.0) == 0,
              "growth profile: serial counter comparison grain insertion");
        ms_profile_reset(serialCounterSim);
        ms_step(serialCounterSim, 0.25);
        MS_ProfileMetrics serialMetrics{};
        ms_profile_get(serialCounterSim, &serialMetrics);
#define CHECK_PROFILE_COUNT_EQUAL(field) \
        check(parallelMetrics.field == serialMetrics.field, \
              "growth profile: parallel reduction mismatch for " #field)
        CHECK_PROFILE_COUNT_EQUAL(grains_visited);
        CHECK_PROFILE_COUNT_EQUAL(grains_skipped_before_birth);
        CHECK_PROFILE_COUNT_EQUAL(nonempty_bounding_boxes);
        CHECK_PROFILE_COUNT_EQUAL(bounding_box_pixels);
        CHECK_PROFILE_COUNT_EQUAL(row_scan_pixels);
        CHECK_PROFILE_COUNT_EQUAL(annulus_pixels);
        CHECK_PROFILE_COUNT_EQUAL(arrival_evaluations);
        CHECK_PROFILE_COUNT_EQUAL(ownership_comparisons);
        CHECK_PROFILE_COUNT_EQUAL(ownership_updates);
        CHECK_PROFILE_COUNT_EQUAL(rows_visited);
        CHECK_PROFILE_COUNT_EQUAL(rows_rejected_vertical);
        CHECK_PROFILE_COUNT_EQUAL(rows_with_candidate_spans);
#undef CHECK_PROFILE_COUNT_EQUAL
        ms_destroy(serialCounterSim);
    }
    omp_set_num_threads(1);
#endif

    ms_profile_reset(sim);
    ms_profile_get(sim, &metrics);
    check(metrics.grains_visited == 0 &&
          metrics.row_scan_pixels == 0 &&
          metrics.arrival_evaluations == 0 &&
          metrics.ownership_comparisons == 0 &&
          metrics.ownership_updates == 0 &&
          metrics.grain_setup_nanoseconds == 0 &&
          metrics.growth_traversal_nanoseconds == 0,
          "growth profile: reset clears counters and stage timings");
    ms_destroy(sim);
}
#endif

void check_grain_area_statistics()
{
    check(ms_get_grain_area_pixels(nullptr, nullptr, 0) == 0,
          "grain areas: null simulation");

    MS_Simulation empty = ms_create(8, 6, 19);
    check(empty != nullptr, "grain areas: empty simulation allocation");
    if (!empty)
        return;
    check(ms_get_grain_area_pixels(empty, nullptr, 0) == 0,
          "grain areas: empty size query");
    ms_destroy(empty);

    MS_Simulation sim = ms_create(12, 8, 91);
    check(sim != nullptr, "grain areas: simulation allocation");
    if (!sim)
        return;

    ms_set_parameters(sim, 0.0, 1.0, 1.0);
    check(ms_test_add_grain(sim, 3.0, 4.0, 0.0, 10.0) == 0,
          "grain areas: first grain insertion");
    check(ms_test_add_grain(sim, 8.0, 4.0, 0.0, 10.0) == 1,
          "grain areas: second grain insertion");
    check(ms_test_add_grain(sim, 6.0, 2.0, 5.0, 1.0) == 2,
          "grain areas: future phantom grain insertion");
    ms_step(sim, 0.25);

    constexpr std::uint64_t sentinel = 0xA5A5A5A5A5A5A5A5ULL;
    std::uint64_t guarded[3] = {sentinel, sentinel, sentinel};
    check(ms_get_grain_area_pixels(sim, guarded, -1) == 3,
          "grain areas: negative capacity returns required count");
    check(guarded[0] == sentinel && guarded[1] == sentinel && guarded[2] == sentinel,
          "grain areas: negative capacity leaves destination untouched");
    check(ms_get_grain_area_pixels(sim, guarded, 2) == 3,
          "grain areas: insufficient capacity returns required count");
    check(guarded[0] == sentinel && guarded[1] == sentinel && guarded[2] == sentinel,
          "grain areas: insufficient capacity leaves destination untouched");
    check(ms_get_grain_area_pixels(sim, nullptr, 3) == 3,
          "grain areas: null destination is a size query");

    std::uint64_t areas[3] = {sentinel, sentinel, sentinel};
    check(ms_get_grain_area_pixels(sim, areas, 3) == 3,
          "grain areas: successful bulk query");
    check(areas[0] > 0 && areas[1] > 0,
          "grain areas: both active grains own pixels");
    check(areas[2] == 0, "grain areas: phantom grain has zero area");

    std::uint64_t expected[3] = {0, 0, 0};
    std::uint64_t ownedPixels = 0;
    for (int y = 0; y < 8; ++y)
    {
        for (int x = 0; x < 12; ++x)
        {
            const int ownerId = ms_test_get_owner(sim, x, y);
            if (ownerId >= 0 && ownerId < 3)
            {
                ++expected[ownerId];
                ++ownedPixels;
            }
        }
    }
    check(areas[0] == expected[0] && areas[1] == expected[1] &&
          areas[2] == expected[2],
          "grain areas: counts match authoritative owner map");
    check(areas[0] + areas[1] + areas[2] == ownedPixels,
          "grain areas: sum equals current owned-pixel count");

    ms_reset(sim, 91);
    check(ms_get_grain_area_pixels(sim, nullptr, 0) == 0,
          "grain areas: reset clears grain count");
    ms_destroy(sim);
}

} // namespace

int main()
{
#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
    omp_set_dynamic(0);
    omp_set_num_threads(1);
    std::cerr << "[INFO] Phase 2D experimental row-parallel build; "
                 "reference cases run at 1, 2, 4, 8 and 16 threads."
              << std::endl;
#endif
    std::cerr << "[RUN] C ABI null and invalid-input contract" << std::endl;
    check(ms_create(0, 4, 1) == nullptr, "zero width must be rejected");
    check(ms_create(4, 0, 1) == nullptr, "zero height must be rejected");
    check(ms_create(-1, 4, 1) == nullptr, "negative width must be rejected");
    check(ms_create(4, -1, 1) == nullptr, "negative height must be rejected");
    check(ms_create(9000, 4, 1) == nullptr, "oversized width must be rejected");
    check(ms_create(4, 9000, 1) == nullptr, "oversized height must be rejected");
    check(ms_get_nucleus_count(nullptr) == 0, "null nucleus count");
    check(ms_get_simulation_time(nullptr) == 0.0, "null simulation time");
    check(ms_get_coverage(nullptr) == 0.0, "null coverage");
    ms_destroy(nullptr);
    ms_reset(nullptr, 1);
    ms_set_parameters(nullptr, 1.0, 1.0, 1.0);
    ms_step(nullptr, 0.1);
    ms_render_rgba(nullptr, nullptr, 0);

    MS_Simulation abi_sim = ms_create(3, 2, 99);
    check(abi_sim != nullptr, "ABI contract: valid simulation allocation");
    if (abi_sim)
    {
        ms_step(abi_sim, std::numeric_limits<double>::quiet_NaN());
        ms_step(abi_sim, std::numeric_limits<double>::infinity());
        ms_step(abi_sim, -std::numeric_limits<double>::infinity());
        ms_step(abi_sim, 0.0);
        ms_step(abi_sim, -0.1);
        check(ms_get_simulation_time(abi_sim) == 0.0,
              "invalid/non-positive dt must not advance simulation");
        std::vector<std::uint8_t> guarded(32, 0xA5);
        ms_render_rgba(abi_sim, nullptr, 12);
        ms_render_rgba(abi_sim, guarded.data(), -1);
        ms_render_rgba(abi_sim, guarded.data(), 11); // smaller than 3*4
        check(std::all_of(guarded.begin(), guarded.end(),
                          [](std::uint8_t value) { return value == 0xA5; }),
              "null destination and invalid strides must leave destination untouched");
        ms_render_rgba(abi_sim, guarded.data(), 16);
        check(guarded[12] == 0xA5 && guarded[13] == 0xA5 &&
              guarded[14] == 0xA5 && guarded[15] == 0xA5,
              "renderer must not overwrite row padding");
        ms_reset(abi_sim, 123);
        check(ms_get_simulation_time(abi_sim) == 0.0,
              "reset must restore simulation time");
        ms_destroy(abi_sim);
    }

    // Finite parameter values are clamped; non-finite values leave the
    // corresponding previous parameter unchanged.
    MS_Simulation parametersA = ms_create(12, 10, 314);
    MS_Simulation parametersB = ms_create(12, 10, 314);
    check(parametersA && parametersB, "parameter validation: simulation allocation");
    if (parametersA && parametersB)
    {
        ms_set_parameters(parametersA, 0.001, 10.0, 20.0);
        ms_set_parameters(parametersA,
                          std::numeric_limits<double>::quiet_NaN(),
                          std::numeric_limits<double>::infinity(),
                          -std::numeric_limits<double>::infinity());
        ms_set_parameters(parametersB, 0.001, 10.0, 20.0);
        advance_partition(parametersA, 0.25, 8);
        advance_partition(parametersB, 0.25, 8);
        compare_generated_runs("non-finite parameters preserve previous values",
                               parametersA, parametersB, 12, 10);
    }
    ms_destroy(parametersA);
    ms_destroy(parametersB);

    // A positive timestep larger than the supported maximum is capped at 0.25.
    MS_Simulation oversizedStep = ms_create(8, 8, 55);
    MS_Simulation cappedStep = ms_create(8, 8, 55);
    check(oversizedStep && cappedStep, "timestep cap: simulation allocation");
    if (oversizedStep && cappedStep)
    {
        ms_set_parameters(oversizedStep, 0.0, 1.0, 1.0);
        ms_set_parameters(cappedStep, 0.0, 1.0, 1.0);
        ms_step(oversizedStep, 10.0);
        ms_step(cappedStep, 0.25);
        check(ms_get_simulation_time(oversizedStep) == 0.25 &&
              ms_get_simulation_time(cappedStep) == 0.25,
              "positive timestep above 0.25 must be capped");
        compare_generated_runs("oversized timestep cap",
                               oversizedStep, cappedStep, 8, 8);
    }
    ms_destroy(oversizedStep);
    ms_destroy(cappedStep);

#ifdef MICROSTRUCTURECORE_PROFILE
    std::cerr << "[RUN] growth profiling counters" << std::endl;
    check_growth_profile_counters();
#endif

    std::cerr << "[RUN] grain pixel-area statistics" << std::endl;
    check_grain_area_statistics();

#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
    std::cerr << "[RUN] stochastic thread-count determinism" << std::endl;
    check_parallel_stochastic_thread_determinism();
#endif

    std::cerr << "[RUN] event stream partition independence" << std::endl;
    check_event_stream_is_partition_independent();

    std::cerr << "[RUN] zero rate and post-completion clock" << std::endl;
    check_zero_rate_and_post_completion_clock();

    std::cerr << "[RUN] available-area nucleation intensity" << std::endl;
    check_available_area_nucleation_intensity();

    std::cerr << "[RUN] no events" << std::endl;
    compare_case("no events", 5, 4, {}, 1.0);

    std::cerr << "[RUN] single nucleus" << std::endl;
    compare_case("single nucleus", 7, 6,
                 {{2.25, 2.75, 0.0, 1.0}}, 3.0);

    std::cerr << "[RUN] event born inside interval" << std::endl;
    compare_case("event born inside interval", 7, 6,
                 {{2.25, 2.75, 0.4, 1.0}}, 2.0);

    std::cerr << "[RUN] event after observation" << std::endl;
    compare_case("event after observation", 5, 5,
                 {{2.5, 2.5, 2.0, 1.0}}, 1.0);

    std::cerr << "[RUN] overlapping unequal velocities" << std::endl;
    compare_case("overlapping unequal velocities", 11, 9,
                 {{2.0, 4.0, 0.0, 1.0},
                  {8.0, 4.0, 0.2, 1.7},
                  {5.0, 1.0, 0.6, 0.8}}, 5.0);

    std::cerr << "[RUN] domain edges and corners" << std::endl;
    compare_case("domain edges and corners", 8, 7,
                 {{0.0, 0.0, 0.0, 1.0},
                  {7.999, 6.999, 0.1, 1.2}}, 4.0);

    std::cerr << "[RUN] conservative row-scan bounds" << std::endl;
    check_row_scan_bounds_match_reference();

    std::cerr << "[RUN] later fast grain replaces ownership" << std::endl;
    compare_case("later fast grain replaces ownership", 9, 5,
                 {{2.0, 2.0, 0.0, 0.5},
                  {6.0, 2.0, 0.0, 2.0}}, 4.0);

    std::cerr << "[RUN] explicit ownership replacement" << std::endl;
    check_late_arrival_does_not_replace_earlier_arrival();

    std::cerr << "[RUN] exact tie keeps first event" << std::endl;
    compare_case("exact tie keeps first event", 5, 3,
                 {{1.5, 1.5, 0.0, 1.0},
                  {3.5, 1.5, 0.0, 1.0}}, 3.0);

    if (failures != 0)
    {
        std::cerr << failures << " test assertion(s) failed.\n";
        return 1;
    }

    std::cout << "All deterministic reference comparisons passed.\n";
    return 0;
}
