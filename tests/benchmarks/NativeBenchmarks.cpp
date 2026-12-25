#include "../../native/MicrostructureCore.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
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
constexpr int kStepsPerRun = 32;
constexpr double kDeltaTime = 1.0 / kStepsPerRun;
constexpr std::uint32_t kSeed = 12345;
constexpr int kRenderWarmupIterations = 5;
constexpr int kRenderMeasuredIterations = 30;

std::string csv_field(const char* value)
{
    if (!value || !*value)
        return "unavailable";
    std::string result = "\"";
    for (const char ch : std::string(value))
    {
        if (ch == '"') result += '"';
        result += ch;
    }
    result += "\"";
    return result;
}

double milliseconds(Clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}

struct Summary
{
    double median = 0.0;
    double minimum = 0.0;
    double maximum = 0.0;
    double mad = 0.0;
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

    std::vector<double> deviations;
    deviations.reserve(values.size());
    for (double value : values)
        deviations.push_back(std::abs(value - median));
    std::sort(deviations.begin(), deviations.end());
    const std::size_t deviation_middle = deviations.size() / 2;
    const double mad = deviations.size() % 2 == 0
        ? (deviations[deviation_middle - 1] + deviations[deviation_middle]) / 2.0
        : deviations[deviation_middle];
    return {median, values.front(), values.back(), mad};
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
    double step_total_ms = 0.0;
    double steps_per_second = 0.0;
    double render_ms = 0.0;
    double coverage = 0.0;
    int nucleus_count = 0;
};

RunResult run_once(int size, int grain_count, bool stochastic)
{
    MS_Simulation sim = ms_create(size, size, kSeed);
    if (!sim)
        throw std::runtime_error("Could not create benchmark simulation");

    try
    {
        const double final_time = kStepsPerRun * kDeltaTime;
        const double rate = stochastic
            ? static_cast<double>(grain_count) /
                  (static_cast<double>(size) * size * final_time)
            : 0.0;
        ms_set_parameters(sim, rate, 35.0, 65.0);
        if (!stochastic)
            add_grid_grains(sim, size, size, grain_count);

        RunResult result;
        const auto step_start = Clock::now();
        for (int i = 0; i < kStepsPerRun; ++i)
            ms_step(sim, kDeltaTime);
        result.step_total_ms = milliseconds(Clock::now() - step_start);
        result.steps_per_second = result.step_total_ms > 0.0
            ? kStepsPerRun * 1000.0 / result.step_total_ms
            : 0.0;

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

void run_case(int size, int grain_count, bool stochastic)
{
    for (int i = 0; i < kWarmupRuns; ++i)
        (void)run_once(size, grain_count, stochastic);

    std::vector<double> step_samples, throughput_samples, render_samples;
    std::vector<double> coverage_samples, nucleus_samples;
    const std::string workload = stochastic ? "stochastic" : "injected";
    const double final_time = kStepsPerRun * kDeltaTime;
    const double nucleation_rate = stochastic
        ? static_cast<double>(grain_count) / (static_cast<double>(size) * size * final_time)
        : 0.0;

    for (int run = 0; run < kMeasuredRuns; ++run)
    {
        const RunResult result = run_once(size, grain_count, stochastic);
        step_samples.push_back(result.step_total_ms);
        throughput_samples.push_back(result.steps_per_second);
        render_samples.push_back(result.render_ms);
        coverage_samples.push_back(result.coverage);
        nucleus_samples.push_back(static_cast<double>(result.nucleus_count));

        const auto emit_raw = [&](const char* metric, double value)
        {
            std::cout << "run," << workload << "," << size << ","
                      << grain_count << "," << kSeed << "," << run << ","
                      << nucleation_rate << ",35.0,65.0," << metric << ","
                      << std::defaultfloat << std::setprecision(std::numeric_limits<double>::max_digits10)
                      << value << ",,,\n";
        };
        emit_raw("step_total_ms", result.step_total_ms);
        emit_raw("steps_per_second", result.steps_per_second);
        emit_raw("render_ms", result.render_ms);
        emit_raw("coverage", result.coverage);
        emit_raw("nucleus_count", static_cast<double>(result.nucleus_count));
    }

    const auto emit_summary = [&](const char* metric, const Summary& summary)
    {
        std::cout << "summary," << workload << "," << size << ","
                  << grain_count << "," << kSeed << ",," << nucleation_rate
                  << ",35.0,65.0," << metric << ","
                  << std::defaultfloat << std::setprecision(std::numeric_limits<double>::max_digits10)
                  << summary.median << "," << summary.minimum << ","
                  << summary.maximum << "," << summary.mad << "\n";
    };
    emit_summary("step_total_ms", summarize(step_samples));
    emit_summary("steps_per_second", summarize(throughput_samples));
    emit_summary("render_ms", summarize(render_samples));
    emit_summary("coverage", summarize(coverage_samples));
    emit_summary("nucleus_count", summarize(nucleus_samples));
}
}

int main()
{
    try
    {
        std::cout << "metadata,schema_version,2\n";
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
        std::cout << "metadata,hardware_threads," << std::thread::hardware_concurrency() << "\n";
#if defined(_WIN32)
        std::cout << "metadata,os,Windows\n";
#elif defined(__APPLE__)
        std::cout << "metadata,os,Apple\n";
#elif defined(__linux__)
        std::cout << "metadata,os,Linux\n";
#else
        std::cout << "metadata,os,unknown\n";
#endif
#if defined(_M_X64) || defined(__x86_64__)
        std::cout << "metadata,architecture,x86_64\n";
#elif defined(_M_ARM64) || defined(__aarch64__)
        std::cout << "metadata,architecture,arm64\n";
#else
        std::cout << "metadata,architecture,unknown\n";
#endif
        const char* cpu_model = std::getenv("PROCESSOR_IDENTIFIER");
        std::cout << "metadata,cpu_model," << csv_field(cpu_model) << "\n";
        const char* machine_name = std::getenv("COMPUTERNAME");
        std::cout << "metadata,machine_name," << csv_field(machine_name) << "\n";
        std::cout << "metadata,build_configuration,";
#ifdef MICROSTRUCTURECORE_BUILD_CONFIG
        std::cout << MICROSTRUCTURECORE_BUILD_CONFIG;
#else
        std::cout << "unspecified";
#endif
        std::cout << "\nmetadata,source_revision,";
#ifdef MICROSTRUCTURECORE_SOURCE_REVISION
        std::cout << MICROSTRUCTURECORE_SOURCE_REVISION;
#else
        std::cout << "unavailable";
#endif
        std::cout << "\nmetadata,seed," << kSeed << "\n";
        std::cout << "metadata,warmup_runs," << kWarmupRuns << "\n";
        std::cout << "metadata,measured_runs," << kMeasuredRuns << "\n";
        std::cout << "metadata,steps_per_run," << kStepsPerRun << "\n";
        std::cout << "metadata,delta_time," << kDeltaTime << "\n";
        std::cout << "metadata,render_warmup_iterations," << kRenderWarmupIterations << "\n";
        std::cout << "metadata,render_measured_iterations," << kRenderMeasuredIterations << "\n";
        std::cout << "record_type,workload,size,grains_or_expected_nuclei,seed,run_index,nucleation_rate,minimum_velocity,maximum_velocity,metric,value,minimum,maximum,mad\n";

        for (const int size : {256, 512, 1024})
            for (const int grains : {16, 64, 256})
                run_case(size, grains, false);
        for (const int size : {256, 512, 1024})
            for (const int expected_nuclei : {4, 16, 64})
                run_case(size, expected_nuclei, true);

        std::cerr << "Benchmark complete. CSV includes raw independent runs and median/minimum/maximum/MAD summaries.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << "\n";
        return 1;
    }
}
