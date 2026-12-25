#include "../../native/MicrostructureCore.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;

constexpr int kWarmupRuns = 2;
constexpr int kMeasuredRuns = 7;
constexpr int kStepsPerRun = 4;
constexpr int kRenderWarmupIterations = 5;
constexpr int kRenderMeasuredIterations = 30;

double milliseconds(Clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}

struct Summary
{
    double median = 0.0;
    double minimum = 0.0;
    double maximum = 0.0;
};

Summary summarize(std::vector<double> values)
{
    if (values.empty())
        throw std::runtime_error("Cannot summarize an empty sample");

    std::sort(values.begin(), values.end());
    const std::size_t middle = values.size() / 2;
    const double median = values.size() % 2 == 0
        ? (values[middle - 1] + values[middle]) / 2.0
        : values[middle];

    return {median, values.front(), values.back()};
}

void add_grid_grains(MS_Simulation sim, int width, int height, int count)
{
    const int columns = std::max(1, static_cast<int>(std::ceil(std::sqrt(count))));
    const int rows = (count + columns - 1) / columns;

    for (int i = 0; i < count; ++i)
    {
        const int column = i % columns;
        const int row = i / columns;
        const double x = (column + 0.5) * width / columns;
        const double y = (row + 0.5) * height / rows;
        const double velocity = 12.0 + (i % 7);
        if (ms_test_add_grain(sim, x, y, 0.0, velocity) < 0)
            throw std::runtime_error("Could not inject benchmark grain");
    }
}

struct RunResult
{
    std::vector<double> step_ms;
    double render_ms = 0.0;
    double coverage = 0.0;
    int nucleus_count = 0;
};

RunResult run_once(int size, int grain_count, bool stochastic)
{
    MS_Simulation sim = ms_create(size, size, 12345);
    if (!sim)
        throw std::runtime_error("Could not create benchmark simulation");

    try
    {
        const double final_time = 1.0;
        const double rate = stochastic
            ? static_cast<double>(grain_count) /
                  (static_cast<double>(size) * size * final_time)
            : 0.0;
        ms_set_parameters(sim, rate, 35.0, 65.0);
        if (!stochastic)
            add_grid_grains(sim, size, size, grain_count);

        RunResult result;
        result.step_ms.reserve(kStepsPerRun);
        for (int i = 0; i < kStepsPerRun; ++i)
        {
            const auto start = Clock::now();
            ms_step(sim, 0.25);
            result.step_ms.push_back(milliseconds(Clock::now() - start));
        }

        std::vector<std::uint8_t> rgba(
            static_cast<std::size_t>(size) * size * 4);

        for (int i = 0; i < kRenderWarmupIterations; ++i)
            ms_render_rgba(sim, rgba.data(), size * 4);

        const auto render_start = Clock::now();
        for (int i = 0; i < kRenderMeasuredIterations; ++i)
            ms_render_rgba(sim, rgba.data(), size * 4);
        result.render_ms =
            milliseconds(Clock::now() - render_start) /
            kRenderMeasuredIterations;

        result.coverage = ms_get_coverage(sim);
        result.nucleus_count = ms_get_nucleus_count(sim);
        ms_destroy(sim);
        return result;
    }
    catch (...)
    {
        ms_destroy(sim);
        throw;
    }
}

void print_summary(const Summary& summary)
{
    std::cout << summary.median << ","
              << summary.minimum << ","
              << summary.maximum;
}

void run_case(int size, int grain_count, bool stochastic)
{
    for (int i = 0; i < kWarmupRuns; ++i)
        (void)run_once(size, grain_count, stochastic);

    std::vector<std::vector<double>> step_samples(kStepsPerRun);
    std::vector<double> render_samples;
    std::vector<double> coverage_samples;
    std::vector<double> nucleus_samples;
    render_samples.reserve(kMeasuredRuns);
    coverage_samples.reserve(kMeasuredRuns);
    nucleus_samples.reserve(kMeasuredRuns);

    for (int run = 0; run < kMeasuredRuns; ++run)
    {
        const RunResult result = run_once(size, grain_count, stochastic);
        for (int step = 0; step < kStepsPerRun; ++step)
            step_samples[step].push_back(result.step_ms[step]);
        render_samples.push_back(result.render_ms);
        coverage_samples.push_back(result.coverage);
        nucleus_samples.push_back(static_cast<double>(result.nucleus_count));
    }

    const double state_mib =
        static_cast<double>(size) * size *
        (sizeof(int) + sizeof(double)) / (1024.0 * 1024.0);
    const double buffer_mib =
        static_cast<double>(size) * size * 4 /
        (1024.0 * 1024.0);

    std::cout << (stochastic ? "stochastic" : "injected") << ","
              << size << "x" << size << ","
              << grain_count << ","
              << kWarmupRuns << ","
              << kMeasuredRuns << ","
              << std::fixed << std::setprecision(3);

    bool first_step = true;
    for (const auto& samples : step_samples)
    {
        if (!first_step)
            std::cout << ",";
        print_summary(summarize(samples));
        first_step = false;
    }

    std::cout << ",";
    print_summary(summarize(render_samples));
    std::cout << ","
              << state_mib << ","
              << buffer_mib << ","
              << summarize(coverage_samples).median << ","
              << summarize(nucleus_samples).median
              << "\n";
}
}

int main()
{
    try
    {
        std::cout << "metadata,compiler,";
#if defined(_MSC_VER)
        std::cout << "MSVC " << _MSC_VER;
#elif defined(__clang__)
        std::cout << "Clang " << __clang_version__;
#elif defined(__GNUC__)
        std::cout << "GCC " << __VERSION__;
#else
        std::cout << "unknown";
#endif
        std::cout << "\nmetadata,cpp_standard,"
#if defined(_MSVC_LANG)
                  << _MSVC_LANG
#else
                  << __cplusplus
#endif
                  << "\n";
        std::cout << "metadata,hardware_threads,"
                  << std::thread::hardware_concurrency() << "\n";
        std::cout << "metadata,warmup_runs," << kWarmupRuns << "\n";
        std::cout << "metadata,measured_runs," << kMeasuredRuns << "\n";
        std::cout << "metadata,steps_per_run," << kStepsPerRun << "\n";
        std::cout << "metadata,render_iterations_per_run,"
                  << kRenderMeasuredIterations << "\n";

        std::cout
            << "workload,size,grains_or_target_nuclei,warmup_runs,measured_runs,"
            << "step1_median_ms,step1_min_ms,step1_max_ms,"
            << "step2_median_ms,step2_min_ms,step2_max_ms,"
            << "step3_median_ms,step3_min_ms,step3_max_ms,"
            << "step4_median_ms,step4_min_ms,step4_max_ms,"
            << "render_median_ms,render_min_ms,render_max_ms,"
            << "state_mib,rgba_buffer_mib,coverage_median,nucleus_count_median\n";

        for (const int size : {256, 512, 1024})
            for (const int grains : {16, 64, 256})
                run_case(size, grains, false);

        // Fixed seed and final time make each stochastic workload repeatable.
        // The requested count is the Poisson expectation, not a forced count.
        for (const int size : {256, 512, 1024})
            for (const int expected_nuclei : {4, 16, 64})
                run_case(size, expected_nuclei, true);

        std::cerr << "Benchmark complete. Timings are medians of independent "
                     "fresh-simulation runs; min/max are reported for spread.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << "\n";
        return 1;
    }
}
