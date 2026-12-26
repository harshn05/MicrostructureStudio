#include "KernelBenchmarkKernels.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef MICROSTRUCTURECORE_COMPILER_ID
#define MICROSTRUCTURECORE_COMPILER_ID "unknown"
#endif
#ifndef MICROSTRUCTURECORE_COMPILER_VERSION
#define MICROSTRUCTURECORE_COMPILER_VERSION "unknown"
#endif
#ifndef MICROSTRUCTURECORE_CXX_STANDARD
#define MICROSTRUCTURECORE_CXX_STANDARD "unknown"
#endif
#ifndef MICROSTRUCTURECORE_BUILD_CONFIG
#define MICROSTRUCTURECORE_BUILD_CONFIG "unknown"
#endif
#ifndef MICROSTRUCTURECORE_SOURCE_REVISION
#define MICROSTRUCTURECORE_SOURCE_REVISION "unavailable"
#endif

namespace
{
using Clock = std::chrono::steady_clock;
using namespace kernel_benchmarks;

constexpr std::uint64_t InputSeed = 12345;
constexpr std::size_t WarmupBlocks = 3;
constexpr std::size_t MeasuredBlocks = 11;
constexpr std::size_t InnerRepetitions = 1;
constexpr double TwoToMinus53 = 1.0 / 9007199254740992.0;

struct HostMetadata
{
    std::string compiler_id = MICROSTRUCTURECORE_COMPILER_ID;
    std::string compiler_version = MICROSTRUCTURECORE_COMPILER_VERSION;
    std::string cxx_standard = MICROSTRUCTURECORE_CXX_STANDARD;
    std::string build_configuration = MICROSTRUCTURECORE_BUILD_CONFIG;
    std::string host_os;
    std::string architecture;
    unsigned int hardware_threads = std::thread::hardware_concurrency();
    std::string cpu_model;
    std::string machine_name;
    std::string source_revision = MICROSTRUCTURECORE_SOURCE_REVISION;
};

struct KernelResult
{
    double checksum = 0.0;
    std::int64_t successful_updates = -1;
};

struct RawSample
{
    std::string family;
    std::string variant;
    std::size_t width = 0;
    std::size_t height = 0;
    std::size_t candidate_count = 0;
    std::size_t owner_arrival_working_set_bytes = 0;
    std::size_t touched_index_count = 0;
    std::string access_pattern;
    int update_fraction_percent = -1;
    std::size_t block_index = 0;
    std::size_t order_position = 0;
    std::size_t inner_repetitions = InnerRepetitions;
    double elapsed_ns = 0.0;
    double ns_per_candidate = 0.0;
    double candidates_per_second = 0.0;
    double checksum = 0.0;
    std::int64_t successful_updates = -1;
    std::uint64_t input_seed = InputSeed;
    std::uint64_t order_seed = 0;
};

struct ArithmeticData
{
    std::vector<GeometryInput> geometry;
    std::vector<double> distances;
    std::vector<double> roots;
    std::vector<ArrivalInput> arrival_inputs;
    std::vector<double> arrivals;
    std::vector<GrowthInput> growth_inputs;
    std::vector<double> growth_arrivals;
    std::vector<std::uint8_t> reached;
    double control_checksum = 0.0;
};

struct OwnershipData
{
    OwnershipWorkload workload;
    std::vector<int> owner;
    std::vector<double> arrival;
    std::size_t result_count = 0;
};

std::string environment_or(const char* name, const std::string& fallback)
{
    const char* value = std::getenv(name);
    return value != nullptr && value[0] != '\0' ? value : fallback;
}

HostMetadata collect_metadata()
{
    HostMetadata metadata;
#if defined(_WIN32)
    const std::string default_os = "Windows";
#elif defined(__APPLE__)
    const std::string default_os = "macOS";
#elif defined(__linux__)
    const std::string default_os = "Linux";
#else
    const std::string default_os = "unknown";
#endif

#if defined(_M_X64) || defined(__x86_64__)
    const std::string default_architecture = "x86_64";
#elif defined(_M_ARM64) || defined(__aarch64__)
    const std::string default_architecture = "arm64";
#elif defined(_M_IX86) || defined(__i386__)
    const std::string default_architecture = "x86";
#else
    const std::string default_architecture = "unknown";
#endif

    metadata.host_os = environment_or("MICROSTRUCTURECORE_HOST_OS", default_os);
    metadata.architecture =
        environment_or("MICROSTRUCTURECORE_ARCHITECTURE", default_architecture);
    metadata.cpu_model = environment_or("MICROSTRUCTURECORE_CPU_MODEL", "unavailable");
    metadata.machine_name = environment_or("MICROSTRUCTURECORE_MACHINE_NAME", "unavailable");
    return metadata;
}

double next_unit_interval(std::mt19937_64& generator)
{
    return static_cast<double>(generator() >> 11) * TwoToMinus53;
}

std::string csv_escape(const std::string& value)
{
    std::string escaped = "\"";
    for (const char character : value)
    {
        if (character == '"')
            escaped += "\"\"";
        else
            escaped += character;
    }
    escaped += '"';
    return escaped;
}

void write_header(std::ostream& output)
{
    output
        << "schema_version,family,variant,width,height,candidate_count,"
        << "owner_arrival_working_set_bytes,touched_index_count,access_pattern,"
        << "update_fraction_percent,block_index,order_position,inner_repetitions,"
        << "elapsed_ns,ns_per_candidate,candidates_per_second,checksum_value,"
        << "successful_update_count,input_seed,order_seed,compiler_id,compiler_version,"
        << "cxx_standard,build_configuration,host_os,architecture,hardware_threads,"
        << "cpu_model,machine_name,source_revision\n";
}

void write_sample(
    std::ostream& output,
    const RawSample& sample,
    const HostMetadata& metadata)
{
    output << "2C2-kernel-v1,"
           << csv_escape(sample.family) << ','
           << csv_escape(sample.variant) << ','
           << sample.width << ','
           << sample.height << ','
           << sample.candidate_count << ','
           << sample.owner_arrival_working_set_bytes << ','
           << sample.touched_index_count << ','
           << csv_escape(sample.access_pattern) << ',';

    if (sample.update_fraction_percent >= 0)
        output << sample.update_fraction_percent;
    output << ','
           << sample.block_index << ','
           << sample.order_position << ','
           << sample.inner_repetitions << ','
           << std::setprecision(17) << sample.elapsed_ns << ','
           << sample.ns_per_candidate << ','
           << sample.candidates_per_second << ','
           << sample.checksum << ',';

    if (sample.successful_updates >= 0)
        output << sample.successful_updates;
    output << ','
           << sample.input_seed << ','
           << sample.order_seed << ','
           << csv_escape(metadata.compiler_id) << ','
           << csv_escape(metadata.compiler_version) << ','
           << csv_escape(metadata.cxx_standard) << ','
           << csv_escape(metadata.build_configuration) << ','
           << csv_escape(metadata.host_os) << ','
           << csv_escape(metadata.architecture) << ','
           << metadata.hardware_threads << ','
           << csv_escape(metadata.cpu_model) << ','
           << csv_escape(metadata.machine_name) << ','
           << csv_escape(metadata.source_revision) << '\n';
}

std::uint64_t make_order_seed(std::size_t group_index, std::uint64_t block_token)
{
    constexpr std::uint64_t Mix = 0x9E3779B97F4A7C15ULL;
    return InputSeed ^ (static_cast<std::uint64_t>(group_index + 1) * Mix) ^
        (block_token * 0xD1B54A32D192ED03ULL);
}

template <typename Prepare, typename Run, typename Consume>
void run_group(
    const std::string& family,
    const std::vector<std::string>& variants,
    std::size_t width,
    std::size_t height,
    std::size_t candidate_count,
    std::size_t owner_arrival_working_set_bytes,
    std::size_t touched_index_count,
    const std::string& access_pattern,
    int update_fraction_percent,
    std::size_t group_index,
    Prepare prepare,
    Run run,
    Consume consume,
    std::vector<RawSample>& samples)
{
    std::vector<std::size_t> variant_indices(variants.size());
    std::iota(variant_indices.begin(), variant_indices.end(), std::size_t{0});

    for (std::size_t warmup = 0; warmup < WarmupBlocks; ++warmup)
    {
        const std::uint64_t order_seed =
            make_order_seed(group_index, 1000 + warmup);
        const auto order = make_permuted_indices(variant_indices, order_seed);
        for (const std::size_t variant_index : order)
        {
            prepare(variant_index);
            run(variant_index);
            (void)consume(variant_index);
        }
    }

    for (std::size_t block = 1; block <= MeasuredBlocks; ++block)
    {
        const std::uint64_t order_seed = make_order_seed(group_index, block);
        const auto order = make_permuted_indices(variant_indices, order_seed);

        for (std::size_t order_position = 0;
             order_position < order.size();
             ++order_position)
        {
            const std::size_t variant_index = order[order_position];
            prepare(variant_index);

            const auto start = Clock::now();
            run(variant_index);
            const auto stop = Clock::now();

            // Consume written results only after the timed kernel call. The
            // checksum/control variant is reported separately, never subtracted.
            const KernelResult result = consume(variant_index);
            const double elapsed_ns =
                std::chrono::duration<double, std::nano>(stop - start).count();
            if (!(elapsed_ns > 0.0) || !std::isfinite(elapsed_ns))
                throw std::runtime_error("A benchmark sample produced an invalid elapsed time.");

            RawSample sample;
            sample.family = family;
            sample.variant = variants[variant_index];
            sample.width = width;
            sample.height = height;
            sample.candidate_count = candidate_count;
            sample.owner_arrival_working_set_bytes = owner_arrival_working_set_bytes;
            sample.touched_index_count = touched_index_count;
            sample.access_pattern = access_pattern;
            sample.update_fraction_percent = update_fraction_percent;
            sample.block_index = block;
            sample.order_position = order_position;
            sample.elapsed_ns = elapsed_ns;
            sample.ns_per_candidate =
                elapsed_ns / static_cast<double>(candidate_count);
            sample.candidates_per_second =
                static_cast<double>(candidate_count) * 1.0e9 / elapsed_ns;
            sample.checksum = result.checksum;
            sample.successful_updates = result.successful_updates;
            sample.order_seed = order_seed;
            samples.push_back(std::move(sample));
        }
    }
}

double checksum_values(const std::vector<double>& values)
{
    double checksum = 0.0;
    for (const double value : values)
        checksum += value;
    return checksum;
}

double checksum_growth(
    const std::vector<double>& arrivals,
    const std::vector<std::uint8_t>& reached)
{
    double checksum = 0.0;
    for (std::size_t i = 0; i < arrivals.size(); ++i)
        checksum += arrivals[i] + (reached[i] != 0 ? 0.001 : 0.0);
    return checksum;
}

void prepare_arithmetic_data(
    std::size_t width,
    std::size_t height,
    std::size_t candidate_count,
    ArithmeticData& data)
{
    std::mt19937_64 generator(InputSeed);
    data.geometry.resize(candidate_count);
    data.distances.resize(candidate_count);
    data.roots.resize(candidate_count);
    data.arrival_inputs.resize(candidate_count);
    data.arrivals.resize(candidate_count);
    data.growth_inputs.resize(candidate_count);
    data.growth_arrivals.resize(candidate_count);
    data.reached.resize(candidate_count);

    for (std::size_t i = 0; i < candidate_count; ++i)
    {
        const double pixel_x =
            static_cast<double>(i % width) + next_unit_interval(generator);
        const double pixel_y =
            static_cast<double>(i / width) + next_unit_interval(generator);
        const double grain_x = next_unit_interval(generator) * static_cast<double>(width);
        const double grain_y = next_unit_interval(generator) * static_cast<double>(height);
        const double birth = 0.1 + 0.4 * next_unit_interval(generator);
        const double velocity = 0.5 + next_unit_interval(generator) * 1.5;
        const double observation_time = 0.5 + next_unit_interval(generator);

        data.geometry[i] = {pixel_x, pixel_y, grain_x, grain_y};

        const double dx = pixel_x - grain_x;
        const double dy = pixel_y - grain_y;
        const double distance_squared = dx * dx + dy * dy;
        data.distances[i] = distance_squared;
        data.arrival_inputs[i] = {
            distance_squared, birth, velocity, observation_time
        };
        data.growth_inputs[i] = {
            pixel_x, pixel_y, grain_x, grain_y,
            birth, velocity, observation_time
        };
    }
}

void run_arithmetic_benchmarks(
    std::vector<RawSample>& samples,
    std::size_t& group_index)
{
    const std::vector<std::string> variants = {
        "squared_distance",
        "square_root",
        "arrival_transform",
        "combined_eligibility",
        "checksum_control"
    };

    for (const std::size_t dimension : {256U, 512U, 1024U})
    {
        const std::size_t width = dimension;
        const std::size_t height = dimension;
        const std::size_t candidate_count = width * height / 4;

        ArithmeticData data;
        prepare_arithmetic_data(width, height, candidate_count, data);

        auto prepare = [](std::size_t) {};
        auto run = [&](std::size_t variant) {
            switch (variant)
            {
            case 0:
                compute_squared_distances(
                    data.geometry.data(), candidate_count, data.roots.data());
                break;
            case 1:
                compute_square_roots(
                    data.distances.data(), candidate_count, data.roots.data());
                break;
            case 2:
                compute_arrival_times(
                    data.arrival_inputs.data(), candidate_count, data.arrivals.data());
                break;
            case 3:
                evaluate_growth_candidates(
                    data.growth_inputs.data(), candidate_count,
                    data.growth_arrivals.data(), data.reached.data());
                break;
            case 4:
                data.control_checksum = 0.0;
                for (const auto& input : data.geometry)
                {
                    data.control_checksum += input.pixel_x;
                    data.control_checksum += input.pixel_y;
                    data.control_checksum += input.grain_x;
                    data.control_checksum += input.grain_y;
                }
                break;
            default:
                throw std::logic_error("Unknown arithmetic benchmark variant.");
            }
        };

        auto consume = [&](std::size_t variant) {
            KernelResult result;
            switch (variant)
            {
            case 0:
            case 1:
                result.checksum = checksum_values(data.roots);
                break;
            case 2:
                result.checksum = checksum_values(data.arrivals);
                break;
            case 3:
                result.checksum =
                    checksum_growth(data.growth_arrivals, data.reached);
                break;
            case 4:
                result.checksum = data.control_checksum;
                break;
            default:
                throw std::logic_error("Unknown arithmetic benchmark result.");
            }
            return result;
        };

        run_group(
            "arithmetic", variants, width, height, candidate_count,
            0, 0, "sequential", -1, group_index++,
            prepare, run, consume, samples);
    }
}

void run_ownership_benchmarks(
    std::vector<RawSample>& samples,
    std::size_t& group_index)
{
    const std::vector<std::string> variants = {
        "compare_only",
        "compare_update"
    };
    const std::vector<std::string> patterns = {
        "contiguous",
        "row_span",
        "permuted_row_span"
    };
    const std::vector<unsigned int> fractions = {0, 25, 50, 100};

    for (const std::size_t dimension : {256U, 512U, 1024U})
    {
        const std::size_t width = dimension;
        const std::size_t height = dimension;
        const std::size_t pixel_count = width * height;
        const std::size_t candidate_count = pixel_count / 4;

        const auto contiguous =
            make_contiguous_indices(width, height, candidate_count);
        const auto row_span = make_row_span_indices(
            width, height, candidate_count, width / 4, width * 3 / 4);
        const auto permuted_row_span =
            make_permuted_indices(row_span, InputSeed);

        const std::vector<std::vector<std::size_t>> index_sets = {
            contiguous, row_span, permuted_row_span
        };

        for (std::size_t pattern_index = 0;
             pattern_index < patterns.size();
             ++pattern_index)
        {
            for (const unsigned int fraction : fractions)
            {
                OwnershipData data;
                data.workload = make_ownership_workload(
                    pixel_count, index_sets[pattern_index], fraction, InputSeed);
                data.owner.resize(pixel_count);
                data.arrival.resize(pixel_count);

                auto prepare = [&](std::size_t) {
                    std::copy(
                        data.workload.initial_owner.begin(),
                        data.workload.initial_owner.end(),
                        data.owner.begin());
                    std::copy(
                        data.workload.initial_arrival.begin(),
                        data.workload.initial_arrival.end(),
                        data.arrival.begin());
                    data.result_count = 0;
                };

                auto run = [&](std::size_t variant) {
                    if (variant == 0)
                    {
                        data.result_count = count_ownership_matches(
                            data.arrival.data(),
                            data.workload.candidates.data(),
                            candidate_count);
                    }
                    else if (variant == 1)
                    {
                        data.result_count = apply_ownership_updates(
                            data.owner.data(),
                            data.arrival.data(),
                            data.workload.candidates.data(),
                            candidate_count);
                    }
                    else
                    {
                        throw std::logic_error("Unknown ownership benchmark variant.");
                    }
                };

                auto consume = [&](std::size_t) {
                    KernelResult result;
                    result.checksum = static_cast<double>(data.result_count);
                    result.successful_updates =
                        static_cast<std::int64_t>(data.result_count);
                    return result;
                };

                run_group(
                    "ownership", variants, width, height, candidate_count,
                    pixel_count * (sizeof(int) + sizeof(double)), candidate_count,
                    patterns[pattern_index], static_cast<int>(fraction),
                    group_index++, prepare, run, consume, samples);
            }
        }
    }
}

void write_csv(
    const std::filesystem::path& output_path,
    const std::vector<RawSample>& samples,
    const HostMetadata& metadata)
{
    if (!output_path.parent_path().empty())
        std::filesystem::create_directories(output_path.parent_path());

    std::ofstream output(output_path, std::ios::out | std::ios::trunc);
    if (!output)
        throw std::runtime_error("Unable to open raw CSV output: " + output_path.string());

    write_header(output);
    for (const auto& sample : samples)
        write_sample(output, sample, metadata);

    output.flush();
    if (!output)
        throw std::runtime_error("Failed while writing raw CSV output.");
}

} // namespace

int main(int argc, char** argv)
{
    try
    {
        if (argc != 2)
        {
            std::cerr
                << "Usage: MicrostructureCoreKernelBenchmarks <raw-output.csv>\n";
            return 2;
        }

        const std::filesystem::path output_path(argv[1]);
        const HostMetadata metadata = collect_metadata();
        std::vector<RawSample> samples;
        samples.reserve(1000);

        std::size_t group_index = 0;
        run_arithmetic_benchmarks(samples, group_index);
        run_ownership_benchmarks(samples, group_index);
        write_csv(output_path, samples, metadata);

        std::cout << "Phase 2C.2 kernel benchmark completed.\n"
                  << "Raw samples: " << samples.size() << '\n'
                  << "Input seed: " << InputSeed << '\n'
                  << "Warm-up blocks per group: " << WarmupBlocks << '\n'
                  << "Measured blocks per group: " << MeasuredBlocks << '\n'
                  << "Raw CSV: " << output_path.string() << '\n'
                  << "No production solver code was linked.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Kernel benchmark failed: " << error.what() << '\n';
        return 1;
    }
}
