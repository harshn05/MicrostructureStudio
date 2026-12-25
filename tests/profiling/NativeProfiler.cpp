#include "../../native/MicrostructureCore.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <fstream>
#include <string>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;
constexpr int kWarmupRuns = 2;
constexpr int kMeasuredRuns = 7;
constexpr int kSteps = 4;
constexpr int kRenderWarmups = 5;
constexpr int kRenderIterations = 30;
std::ofstream rawOutput;

const char* profile_mode()
{
#ifdef MICROSTRUCTURECORE_PROFILE
    return "enabled";
#else
    return "disabled";
#endif
}

const char* build_configuration()
{
#ifdef MICROSTRUCTURECORE_BUILD_CONFIG
    return MICROSTRUCTURECORE_BUILD_CONFIG;
#else
    return "unknown";
#endif
}

const char* source_revision()
{
#ifdef MICROSTRUCTURECORE_SOURCE_REVISION
    return MICROSTRUCTURECORE_SOURCE_REVISION;
#else
    return "unknown";
#endif
}

double milliseconds(Clock::duration value)
{
    return std::chrono::duration<double, std::milli>(value).count();
}

struct Summary
{
    double median;
    double minimum;
    double maximum;
};

Summary summarize(std::vector<double> values)
{
    if (values.empty())
        throw std::runtime_error("Empty profiling sample");
    std::sort(values.begin(), values.end());
    const auto n = values.size();
    return {n % 2 ? values[n / 2] : (values[n / 2 - 1] + values[n / 2]) / 2.0,
            values.front(), values.back()};
}

void print(const Summary& s)
{
    std::cout << s.median << "," << s.minimum << "," << s.maximum;
}

void inject_grains(MS_Simulation sim, int size, int count)
{
    const int columns = std::max(1, static_cast<int>(std::ceil(std::sqrt(count))));
    const int rows = (count + columns - 1) / columns;
    for (int i = 0; i < count; ++i)
    {
        const int column = i % columns;
        const int row = i / columns;
        const double x = (column + 0.5) * size / columns;
        const double y = (row + 0.5) * size / rows;
        if (ms_test_add_grain(sim, x, y, 0.0, 12.0 + (i % 7)) < 0)
            throw std::runtime_error("Could not inject profiling grain");
    }
}

struct Sample
{
    double nucleation_ms = 0.0;
    double growth_ms = 0.0;
    double render_ms = 0.0;
    double external_step_ms = 0.0;
    double external_render_ms = 0.0;
    double bounding_box_pixels = 0.0;
    double row_scan_pixels = 0.0;
    double annulus_pixels = 0.0;
    double ownership_updates = 0.0;
    double grains_visited = 0.0;
    double grains_skipped_before_birth = 0.0;
    double nonempty_bounding_boxes = 0.0;
    double rows_visited = 0.0;
    double rows_rejected_vertical = 0.0;
    double rows_with_candidate_spans = 0.0;
    double arrival_evaluations = 0.0;
    double ownership_comparisons = 0.0;
    double grain_setup_ms = 0.0;
    double row_chord_ms = 0.0;
    double candidate_processing_ms = 0.0;
    double render_edge_pixels_per_frame = 0.0;
    double coverage = 0.0;
    double nucleus_count = 0.0;
};

Sample run_once(int size, int grains, bool stochastic)
{
    MS_Simulation sim = ms_create(size, size, 12345);
    if (!sim)
        throw std::runtime_error("Could not create profiling simulation");

    try
    {
        const double final_time = 1.0;
        const double rate = stochastic
            ? static_cast<double>(grains) /
                  (static_cast<double>(size) * size * final_time)
            : 0.0;
        ms_set_parameters(sim, rate, 35.0, 65.0);
        if (!stochastic)
            inject_grains(sim, size, grains);
#ifdef MICROSTRUCTURECORE_PROFILE
        ms_profile_reset(sim);
#endif

        Sample sample;
        const auto stepStart = Clock::now();
        for (int i = 0; i < kSteps; ++i)
            ms_step(sim, 0.25);
        sample.external_step_ms = milliseconds(Clock::now() - stepStart);

#ifdef MICROSTRUCTURECORE_PROFILE
        MS_ProfileMetrics stepMetrics{};
        ms_profile_get(sim, &stepMetrics);
        sample.nucleation_ms = stepMetrics.nucleation_nanoseconds / 1.0e6;
        sample.growth_ms = stepMetrics.growth_nanoseconds / 1.0e6;
        sample.bounding_box_pixels = static_cast<double>(stepMetrics.bounding_box_pixels);
        sample.row_scan_pixels = static_cast<double>(stepMetrics.row_scan_pixels);
        sample.annulus_pixels = static_cast<double>(stepMetrics.annulus_pixels);
        sample.ownership_updates = static_cast<double>(stepMetrics.ownership_updates);
        sample.grains_visited = static_cast<double>(stepMetrics.grains_visited);
        sample.grains_skipped_before_birth =
            static_cast<double>(stepMetrics.grains_skipped_before_birth);
        sample.nonempty_bounding_boxes =
            static_cast<double>(stepMetrics.nonempty_bounding_boxes);
        sample.rows_visited = static_cast<double>(stepMetrics.rows_visited);
        sample.rows_rejected_vertical =
            static_cast<double>(stepMetrics.rows_rejected_vertical);
        sample.rows_with_candidate_spans =
            static_cast<double>(stepMetrics.rows_with_candidate_spans);
        sample.arrival_evaluations =
            static_cast<double>(stepMetrics.arrival_evaluations);
        sample.ownership_comparisons =
            static_cast<double>(stepMetrics.ownership_comparisons);
        sample.grain_setup_ms = stepMetrics.grain_setup_nanoseconds / 1.0e6;
        sample.row_chord_ms = stepMetrics.row_chord_nanoseconds / 1.0e6;
        sample.candidate_processing_ms =
            stepMetrics.candidate_processing_nanoseconds / 1.0e6;
#endif

        std::vector<std::uint8_t> rgba(static_cast<std::size_t>(size) * size * 4);
        for (int i = 0; i < kRenderWarmups; ++i)
            ms_render_rgba(sim, rgba.data(), size * 4);

#ifdef MICROSTRUCTURECORE_PROFILE
        ms_profile_reset(sim);
#endif
        const auto renderStart = Clock::now();
        for (int i = 0; i < kRenderIterations; ++i)
            ms_render_rgba(sim, rgba.data(), size * 4);
        sample.external_render_ms =
            milliseconds(Clock::now() - renderStart) / kRenderIterations;

#ifdef MICROSTRUCTURECORE_PROFILE
        MS_ProfileMetrics renderMetrics{};
        ms_profile_get(sim, &renderMetrics);
        sample.render_ms =
            renderMetrics.render_nanoseconds / 1.0e6 / kRenderIterations;
        sample.render_edge_pixels_per_frame =
            static_cast<double>(renderMetrics.render_edge_pixels) / kRenderIterations;
#endif
        sample.coverage = ms_get_coverage(sim);
        sample.nucleus_count = static_cast<double>(ms_get_nucleus_count(sim));
        ms_destroy(sim);
        return sample;
    }
    catch (...)
    {
        ms_destroy(sim);
        throw;
    }
}

void write_raw_header()
{
    if (!rawOutput)
        return;
    rawOutput << "schema_version,profile_instrumentation,build_configuration,source_revision,compiler,hardware_threads,seed,warmup_runs,measured_runs,steps_per_sample,render_iterations_per_sample,workload,size,grains_or_target_nuclei,run_index,nucleation_ms,growth_ms,external_step_ms,render_ms,external_render_ms,bounding_box_pixels,row_scan_pixels,annulus_pixels,ownership_updates,grains_visited,grains_skipped_before_birth,nonempty_bounding_boxes,rows_visited,rows_rejected_vertical,rows_with_candidate_spans,arrival_evaluations,ownership_comparisons,grain_setup_ms,row_chord_ms,candidate_processing_ms,render_edge_pixels_per_frame,coverage,nucleus_count\\n";
}

void write_raw_samples(const std::vector<Sample>& samples, int size, int grains, bool stochastic)
{
    if (!rawOutput)
        return;
    for (std::size_t i = 0; i < samples.size(); ++i)
    {
        const auto& s = samples[i];
        rawOutput << "2C1-raw-v1," << profile_mode() << "," << build_configuration()
                  << "," << source_revision() << ",";
#if defined(_MSC_VER)
        rawOutput << "MSVC-" << _MSC_VER;
#else
        rawOutput << "non-MSVC";
#endif
        rawOutput << "," << std::thread::hardware_concurrency() << ",12345,"
                  << kWarmupRuns << "," << kMeasuredRuns << "," << kSteps << ","
                  << kRenderIterations << "," << (stochastic ? "stochastic" : "injected")
                  << "," << size << "," << grains << "," << (i + 1);
#define WRITE_RAW(name) rawOutput << "," << std::setprecision(17) << s.name
        WRITE_RAW(nucleation_ms);
        WRITE_RAW(growth_ms);
        WRITE_RAW(external_step_ms);
        WRITE_RAW(render_ms);
        WRITE_RAW(external_render_ms);
        WRITE_RAW(bounding_box_pixels);
        WRITE_RAW(row_scan_pixels);
        WRITE_RAW(annulus_pixels);
        WRITE_RAW(ownership_updates);
        WRITE_RAW(grains_visited);
        WRITE_RAW(grains_skipped_before_birth);
        WRITE_RAW(nonempty_bounding_boxes);
        WRITE_RAW(rows_visited);
        WRITE_RAW(rows_rejected_vertical);
        WRITE_RAW(rows_with_candidate_spans);
        WRITE_RAW(arrival_evaluations);
        WRITE_RAW(ownership_comparisons);
        WRITE_RAW(grain_setup_ms);
        WRITE_RAW(row_chord_ms);
        WRITE_RAW(candidate_processing_ms);
        WRITE_RAW(render_edge_pixels_per_frame);
        WRITE_RAW(coverage);
        WRITE_RAW(nucleus_count);
#undef WRITE_RAW
        rawOutput << "\\n";
    }
    rawOutput.flush();
}

template <typename Getter>
Summary summarize_samples(const std::vector<Sample>& samples, Getter getter)
{
    std::vector<double> values;
    values.reserve(samples.size());
    for (const auto& sample : samples)
        values.push_back(getter(sample));
    return summarize(std::move(values));
}

void run_case(int size, int grains, bool stochastic)
{
    for (int i = 0; i < kWarmupRuns; ++i)
        (void)run_once(size, grains, stochastic);

    std::vector<Sample> samples;
    samples.reserve(kMeasuredRuns);
    for (int i = 0; i < kMeasuredRuns; ++i)
        samples.push_back(run_once(size, grains, stochastic));

    write_raw_samples(samples, size, grains, stochastic);

    std::cout << (stochastic ? "stochastic" : "injected") << ","
              << size << "x" << size << "," << grains << ","
              << std::fixed << std::setprecision(3);
#define PRINT_METRIC(name) print(summarize_samples(samples, [](const Sample& s) { return s.name; }))
    PRINT_METRIC(nucleation_ms); std::cout << ",";
    PRINT_METRIC(growth_ms); std::cout << ",";
    PRINT_METRIC(external_step_ms); std::cout << ",";
    PRINT_METRIC(render_ms); std::cout << ",";
    PRINT_METRIC(external_render_ms); std::cout << ",";
    PRINT_METRIC(bounding_box_pixels); std::cout << ",";
    PRINT_METRIC(row_scan_pixels); std::cout << ",";
    PRINT_METRIC(annulus_pixels); std::cout << ",";
    PRINT_METRIC(ownership_updates); std::cout << ",";
    PRINT_METRIC(grains_visited); std::cout << ",";
    PRINT_METRIC(grains_skipped_before_birth); std::cout << ",";
    PRINT_METRIC(nonempty_bounding_boxes); std::cout << ",";
    PRINT_METRIC(rows_visited); std::cout << ",";
    PRINT_METRIC(rows_rejected_vertical); std::cout << ",";
    PRINT_METRIC(rows_with_candidate_spans); std::cout << ",";
    PRINT_METRIC(arrival_evaluations); std::cout << ",";
    PRINT_METRIC(ownership_comparisons); std::cout << ",";
    PRINT_METRIC(grain_setup_ms); std::cout << ",";
    PRINT_METRIC(row_chord_ms); std::cout << ",";
    PRINT_METRIC(candidate_processing_ms); std::cout << ",";
    PRINT_METRIC(render_edge_pixels_per_frame); std::cout << ",";
    PRINT_METRIC(coverage); std::cout << ",";
    PRINT_METRIC(nucleus_count);
#undef PRINT_METRIC
    std::cout << "\n";
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 2)
            throw std::runtime_error("Usage: MicrostructureCoreProfiler[Baseline].exe <raw-output.csv>");
        rawOutput.open(argv[1], std::ios::out | std::ios::trunc);
        if (!rawOutput)
            throw std::runtime_error(std::string("Could not open raw CSV output: ") + argv[1]);
        write_raw_header();
        std::cout << "metadata,compiler,";
#if defined(_MSC_VER)
        std::cout << "MSVC " << _MSC_VER;
#else
        std::cout << "non-MSVC";
#endif
        std::cout << "\nmetadata,hardware_threads,"
                  << std::thread::hardware_concurrency() << "\n";
#ifdef MICROSTRUCTURECORE_PROFILE
        std::cout << "metadata,profile_instrumentation,enabled\n";
#else
        std::cout << "metadata,profile_instrumentation,disabled\n";
#endif
#ifdef MICROSTRUCTURECORE_BUILD_CONFIG
        std::cout << "metadata,build_configuration,"
                  << MICROSTRUCTURECORE_BUILD_CONFIG << "\n";
#endif
#ifdef MICROSTRUCTURECORE_SOURCE_REVISION
        std::cout << "metadata,source_revision,"
                  << MICROSTRUCTURECORE_SOURCE_REVISION << "\n";
#endif
        std::cout << "metadata,profiling_schema,2C1-raw-v1\n";
        std::cout << "metadata,seed,12345\n";
        std::cout << "metadata,warmup_runs," << kWarmupRuns << "\n";
        std::cout << "metadata,measured_runs," << kMeasuredRuns << "\n";
        std::cout << "metadata,steps_per_sample," << kSteps << "\n";
        std::cout << "metadata,render_iterations_per_sample,"
                  << kRenderIterations << "\n";
        std::cout
            << "workload,size,grains_or_target_nuclei,"
            << "nucleation_median_ms,nucleation_min_ms,nucleation_max_ms,"
            << "growth_median_ms,growth_min_ms,growth_max_ms,"
            << "external_step_median_ms,external_step_min_ms,external_step_max_ms,"
            << "instrumented_render_median_ms,instrumented_render_min_ms,instrumented_render_max_ms,"
            << "external_render_median_ms,external_render_min_ms,external_render_max_ms,"
            << "bounding_box_pixels_median,bounding_box_pixels_min,bounding_box_pixels_max,"
            << "row_scan_pixels_median,row_scan_pixels_min,row_scan_pixels_max,"
            << "annulus_pixels_median,annulus_pixels_min,annulus_pixels_max,"
            << "ownership_updates_median,ownership_updates_min,ownership_updates_max,"
            << "grains_visited_median,grains_visited_min,grains_visited_max,"
            << "grains_skipped_before_birth_median,grains_skipped_before_birth_min,grains_skipped_before_birth_max,"
            << "nonempty_bounding_boxes_median,nonempty_bounding_boxes_min,nonempty_bounding_boxes_max,"
            << "rows_visited_median,rows_visited_min,rows_visited_max,"
            << "rows_rejected_vertical_median,rows_rejected_vertical_min,rows_rejected_vertical_max,"
            << "rows_with_candidate_spans_median,rows_with_candidate_spans_min,rows_with_candidate_spans_max,"
            << "arrival_evaluations_median,arrival_evaluations_min,arrival_evaluations_max,"
            << "ownership_comparisons_median,ownership_comparisons_min,ownership_comparisons_max,"
            << "grain_setup_median_ms,grain_setup_min_ms,grain_setup_max_ms,"
            << "row_chord_median_ms,row_chord_min_ms,row_chord_max_ms,"
            << "candidate_processing_median_ms,candidate_processing_min_ms,candidate_processing_max_ms,"
            << "render_edge_pixels_per_frame_median,render_edge_pixels_per_frame_min,render_edge_pixels_per_frame_max,"
            << "coverage_median,coverage_min,coverage_max,"
            << "nucleus_count_median,nucleus_count_min,nucleus_count_max\n";

        for (const int size : {256, 512, 1024})
            for (const int grains : {16, 64, 256})
                run_case(size, grains, false);

        for (const int size : {256, 512, 1024})
            for (const int expected_nuclei : {4, 16, 64})
                run_case(size, expected_nuclei, true);

        std::cerr << "Profiling complete. Stage timers include timer-call overhead. "
                     "Compare external_step_ms from the instrumented and uninstrumented "
                     "runs to estimate instrumentation perturbation.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Profiling failed: " << error.what() << "\n";
        return 1;
    }
}
