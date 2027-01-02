#include "../../native/MicrostructureCore.h"

#include <omp.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#ifndef MICROSTRUCTURECORE_PHASE2D_SERIAL_LIBRARY
#define MICROSTRUCTURECORE_PHASE2D_SERIAL_LIBRARY "MicrostructureCorePhase2DSerial"
#endif
#ifndef MICROSTRUCTURECORE_PHASE2D_PARALLEL_LIBRARY
#define MICROSTRUCTURECORE_PHASE2D_PARALLEL_LIBRARY "MicrostructureCorePhase2DParallel"
#endif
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

constexpr std::uint32_t kInputSeed = 12345;
constexpr std::uint64_t kOrderSeed = 0x2D20261226ULL;
constexpr int kWarmupBlocks = 3;
constexpr int kMeasuredBlocks = 11;
constexpr int kStepsPerSample = 4;
constexpr int kRenderWarmupIterations = 2;
constexpr int kRenderMeasuredIterations = 10;
constexpr double kDeltaTime = 0.25;
constexpr double kFinalTime = kStepsPerSample * kDeltaTime;

struct Variant
{
    const char* name;
    int requestedThreads;
    bool parallel;
};

const std::array<Variant, 6> kVariants{{
    {"serial", 1, false},
    {"parallel_1", 1, true},
    {"parallel_2", 2, true},
    {"parallel_4", 4, true},
    {"parallel_8", 8, true},
    {"parallel_16", 16, true},
}};

struct Workload
{
    std::string name;
    std::string type;
    int size = 0;
    int grainsOrExpectedNuclei = 0;
    bool stochastic = false;
};

struct HostMetadata
{
    std::string compilerId = MICROSTRUCTURECORE_COMPILER_ID;
    std::string compilerVersion = MICROSTRUCTURECORE_COMPILER_VERSION;
    std::string cxxStandard = MICROSTRUCTURECORE_CXX_STANDARD;
    std::string buildConfiguration = MICROSTRUCTURECORE_BUILD_CONFIG;
    std::string hostOs;
    std::string architecture;
    unsigned int hardwareThreads = std::thread::hardware_concurrency();
    std::string cpuModel;
    std::string machineName;
    std::string sourceRevision = MICROSTRUCTURECORE_SOURCE_REVISION;
    int openMpVersion = 0;
};

struct Snapshot
{
    double finalTime = 0.0;
    double coverage = 0.0;
    int nucleusCount = 0;
    std::vector<int> owners;
    std::vector<double> arrivals;
    std::vector<std::uint8_t> rgba;
    std::string hash;
};

struct BlockResult
{
    std::size_t variantIndex = 0;
    std::size_t orderPosition = 0;
    double elapsedNs = 0.0;
    double renderElapsedNs = 0.0;
    int actualThreads = 1;
    Snapshot snapshot;
};

struct RawSample
{
    Workload workload;
    int blockIndex = 0;
    std::size_t variantIndex = 0;
    int actualThreads = 1;
    std::uint64_t orderSeed = 0;
    std::size_t orderPosition = 0;
    double elapsedNs = 0.0;
    double nsPerStep = 0.0;
    double stepsPerSecond = 0.0;
    double renderElapsedNs = 0.0;
    double renderNsPerFrame = 0.0;
    double finalTime = 0.0;
    double coverage = 0.0;
    int nucleusCount = 0;
    std::string stateHash;
};

std::string environment_or(const char* name, const std::string& fallback)
{
#if defined(_MSC_VER)
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || value == nullptr)
        return fallback;

    const std::string result = length > 1 ? value : fallback;
    std::free(value);
    return result;
#else
    const char* value = std::getenv(name);
    return value != nullptr && value[0] != '\0' ? value : fallback;
#endif
}

HostMetadata collect_metadata()
{
    HostMetadata metadata;
    metadata.buildConfiguration = environment_or(
        "MICROSTRUCTURECORE_BUILD_CONFIGURATION", metadata.buildConfiguration);
#if defined(_WIN32)
    const std::string defaultOs = "Windows";
#elif defined(__APPLE__)
    const std::string defaultOs = "macOS";
#elif defined(__linux__)
    const std::string defaultOs = "Linux";
#else
    const std::string defaultOs = "unknown";
#endif

#if defined(_M_X64) || defined(__x86_64__)
    const std::string defaultArchitecture = "x86_64";
#elif defined(_M_ARM64) || defined(__aarch64__)
    const std::string defaultArchitecture = "arm64";
#elif defined(_M_IX86) || defined(__i386__)
    const std::string defaultArchitecture = "x86";
#else
    const std::string defaultArchitecture = "unknown";
#endif

    metadata.hostOs = environment_or("MICROSTRUCTURECORE_HOST_OS", defaultOs);
    metadata.architecture =
        environment_or("MICROSTRUCTURECORE_ARCHITECTURE", defaultArchitecture);
    metadata.cpuModel = environment_or("MICROSTRUCTURECORE_CPU_MODEL", "unavailable");
    metadata.machineName = environment_or("MICROSTRUCTURECORE_MACHINE_NAME", "unavailable");
#ifdef _OPENMP
    metadata.openMpVersion = _OPENMP;
#endif
    return metadata;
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

class DynamicLibrary
{
public:
    explicit DynamicLibrary(const std::filesystem::path& path)
        : path_(path)
    {
#if defined(_WIN32)
        handle_ = LoadLibraryW(path.c_str());
        if (!handle_)
        {
            std::ostringstream message;
            message << "Could not load " << path.string()
                    << " (Windows error " << GetLastError() << ")";
            throw std::runtime_error(message.str());
        }
#else
        handle_ = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!handle_)
        {
            const char* error = dlerror();
            throw std::runtime_error("Could not load " + path.string() + ": " +
                                     (error ? error : "unknown loader error"));
        }
#endif
    }

    ~DynamicLibrary()
    {
#if defined(_WIN32)
        if (handle_)
            FreeLibrary(static_cast<HMODULE>(handle_));
#else
        if (handle_)
            dlclose(handle_);
#endif
    }

    DynamicLibrary(const DynamicLibrary&) = delete;
    DynamicLibrary& operator=(const DynamicLibrary&) = delete;

    template <typename Function>
    Function get(const char* symbolName) const
    {
#if defined(_WIN32)
        const auto address =
            GetProcAddress(static_cast<HMODULE>(handle_), symbolName);
        if (!address)
            throw std::runtime_error("Missing export " + std::string(symbolName) +
                                     " in " + path_.string());
        return reinterpret_cast<Function>(address);
#else
        dlerror();
        void* address = dlsym(handle_, symbolName);
        const char* error = dlerror();
        if (error || !address)
            throw std::runtime_error("Missing export " + std::string(symbolName) +
                                     " in " + path_.string() + ": " +
                                     (error ? error : "unknown loader error"));
        return reinterpret_cast<Function>(address);
#endif
    }

private:
    std::filesystem::path path_;
    void* handle_ = nullptr;
};

using CreateFunction = MS_Simulation (MS_CALL *)(int, int, std::uint32_t);
using DestroyFunction = void (MS_CALL *)(MS_Simulation);
using SetParametersFunction = void (MS_CALL *)(MS_Simulation, double, double, double);
using StepFunction = void (MS_CALL *)(MS_Simulation, double);
using RenderFunction = void (MS_CALL *)(MS_Simulation, std::uint8_t*, int);
using NucleusCountFunction = int (MS_CALL *)(MS_Simulation);
using SimulationTimeFunction = double (MS_CALL *)(MS_Simulation);
using CoverageFunction = double (MS_CALL *)(MS_Simulation);
using AddGrainFunction = int (MS_CALL *)(MS_Simulation, double, double, double, double);
using CopyStateFunction = int (MS_CALL *)(MS_Simulation, int*, double*, std::uint64_t);

class EngineApi
{
public:
    explicit EngineApi(const std::filesystem::path& path)
        : library_(path),
          create(library_.get<CreateFunction>("ms_create")),
          destroy(library_.get<DestroyFunction>("ms_destroy")),
          setParameters(library_.get<SetParametersFunction>("ms_set_parameters")),
          step(library_.get<StepFunction>("ms_step")),
          render(library_.get<RenderFunction>("ms_render_rgba")),
          getNucleusCount(library_.get<NucleusCountFunction>("ms_get_nucleus_count")),
          getSimulationTime(library_.get<SimulationTimeFunction>("ms_get_simulation_time")),
          getCoverage(library_.get<CoverageFunction>("ms_get_coverage")),
          addGrain(library_.get<AddGrainFunction>("ms_test_add_grain")),
          copyState(library_.get<CopyStateFunction>("ms_test_copy_state"))
    {
    }

    DynamicLibrary library_;
    CreateFunction create;
    DestroyFunction destroy;
    SetParametersFunction setParameters;
    StepFunction step;
    RenderFunction render;
    NucleusCountFunction getNucleusCount;
    SimulationTimeFunction getSimulationTime;
    CoverageFunction getCoverage;
    AddGrainFunction addGrain;
    CopyStateFunction copyState;
};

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

void verify_openmp_thread_counts()
{
    omp_set_dynamic(0);
    for (const int requested : {1, 2, 4, 8, 16})
    {
        omp_set_num_threads(requested);
        const int actual = actual_openmp_team_size();
        if (actual != requested)
        {
            throw std::runtime_error(
                "OpenMP runtime created " + std::to_string(actual) +
                " threads when " + std::to_string(requested) + " were requested");
        }
    }
    omp_set_num_threads(1);
}

void add_grid_grains(EngineApi& engine, MS_Simulation simulation,
                     int size, int count)
{
    const int columns =
        std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count)))));
    const int rows = (count + columns - 1) / columns;

    for (int i = 0; i < count; ++i)
    {
        const int column = i % columns;
        const int row = i / columns;
        const double x = (column + 0.5) * size / columns;
        const double y = (row + 0.5) * size / rows;
        const double velocity = 12.0 + (i % 7);
        if (engine.addGrain(simulation, x, y, 0.0, velocity) < 0)
            throw std::runtime_error("Could not inject benchmark grain");
    }
}

std::uint64_t fnv1a_append(std::uint64_t hash, const void* data, std::size_t size)
{
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i)
    {
        hash ^= bytes[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::string snapshot_hash(const Snapshot& snapshot)
{
    std::uint64_t hash = 14695981039346656037ULL;
    hash = fnv1a_append(hash, &snapshot.finalTime, sizeof(snapshot.finalTime));
    hash = fnv1a_append(hash, &snapshot.coverage, sizeof(snapshot.coverage));
    hash = fnv1a_append(hash, &snapshot.nucleusCount, sizeof(snapshot.nucleusCount));
    if (!snapshot.owners.empty())
        hash = fnv1a_append(hash, snapshot.owners.data(),
                            snapshot.owners.size() * sizeof(snapshot.owners[0]));
    if (!snapshot.arrivals.empty())
        hash = fnv1a_append(hash, snapshot.arrivals.data(),
                            snapshot.arrivals.size() * sizeof(snapshot.arrivals[0]));
    if (!snapshot.rgba.empty())
        hash = fnv1a_append(hash, snapshot.rgba.data(), snapshot.rgba.size());

    std::ostringstream formatted;
    formatted << std::hex << std::setfill('0') << std::setw(16) << hash;
    return formatted.str();
}

Snapshot capture_snapshot(EngineApi& engine, MS_Simulation simulation,
                           const Workload& workload)
{
    Snapshot snapshot;
    snapshot.finalTime = engine.getSimulationTime(simulation);
    snapshot.coverage = engine.getCoverage(simulation);
    snapshot.nucleusCount = engine.getNucleusCount(simulation);

    const std::size_t pixelCount =
        static_cast<std::size_t>(workload.size) * workload.size;
    snapshot.owners.resize(pixelCount);
    snapshot.arrivals.resize(pixelCount);
    if (!engine.copyState(simulation, snapshot.owners.data(),
                          snapshot.arrivals.data(),
                          static_cast<std::uint64_t>(pixelCount)))
    {
        throw std::runtime_error("Could not copy the simulation owner/arrival state");
    }

    snapshot.rgba.resize(pixelCount * 4);
    engine.render(simulation, snapshot.rgba.data(), workload.size * 4);
    snapshot.hash = snapshot_hash(snapshot);
    return snapshot;
}

bool same_double_bits(double left, double right)
{
    std::uint64_t leftBits = 0;
    std::uint64_t rightBits = 0;
    static_assert(sizeof(leftBits) == sizeof(left), "Unexpected double width");
    std::memcpy(&leftBits, &left, sizeof(left));
    std::memcpy(&rightBits, &right, sizeof(right));
    return leftBits == rightBits;
}

void verify_same_snapshot(const Snapshot& reference, const Snapshot& candidate,
                          const Workload& workload, const std::string& variant,
                          int blockIndex)
{
    const std::string context = workload.name + ", block " +
        std::to_string(blockIndex) + ", variant " + variant;

    if (!same_double_bits(reference.finalTime, candidate.finalTime) ||
        !same_double_bits(reference.coverage, candidate.coverage) ||
        reference.nucleusCount != candidate.nucleusCount)
        throw std::runtime_error(context + ": final simulation metrics differ");

    if (reference.owners != candidate.owners)
        throw std::runtime_error(context + ": pixel owner map differs from serial");

    if (reference.arrivals.size() != candidate.arrivals.size() ||
        (!reference.arrivals.empty() &&
         std::memcmp(reference.arrivals.data(), candidate.arrivals.data(),
                     reference.arrivals.size() * sizeof(double)) != 0))
        throw std::runtime_error(context + ": pixel arrival array differs from serial");

    if (reference.rgba != candidate.rgba)
        throw std::runtime_error(context + ": rendered RGBA differs from serial");

    if (reference.hash != candidate.hash)
        throw std::runtime_error(context + ": state hash differs from serial");
}

std::uint64_t make_order_seed(std::size_t workloadIndex, int blockToken)
{
    constexpr std::uint64_t mixA = 0x9E3779B97F4A7C15ULL;
    constexpr std::uint64_t mixB = 0xD1B54A32D192ED03ULL;
    return kOrderSeed ^
        (static_cast<std::uint64_t>(workloadIndex + 1) * mixA) ^
        (static_cast<std::uint64_t>(blockToken + 1) * mixB);
}

std::vector<std::size_t> shuffled_variant_order(std::uint64_t seed)
{
    std::vector<std::size_t> order(kVariants.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::mt19937_64 generator(seed);
    std::shuffle(order.begin(), order.end(), generator);
    return order;
}

BlockResult run_variant(EngineApi& engine, const Workload& workload,
                        std::size_t variantIndex, std::size_t orderPosition)
{
    const Variant& variant = kVariants.at(variantIndex);
    int actualThreads = 1;
    if (variant.parallel)
    {
        omp_set_num_threads(variant.requestedThreads);
        actualThreads = variant.requestedThreads;
    }
    else
    {
        omp_set_num_threads(1);
    }

    MS_Simulation simulation =
        engine.create(workload.size, workload.size, kInputSeed);
    if (!simulation)
        throw std::runtime_error("Could not create simulation for " + workload.name);

    try
    {
        const double rate = workload.stochastic
            ? static_cast<double>(workload.grainsOrExpectedNuclei) /
                (static_cast<double>(workload.size) * workload.size * kFinalTime)
            : 0.0;
        engine.setParameters(simulation, rate, 35.0, 65.0);
        if (!workload.stochastic)
            add_grid_grains(engine, simulation, workload.size,
                            workload.grainsOrExpectedNuclei);

        const auto start = Clock::now();
        for (int step = 0; step < kStepsPerSample; ++step)
            engine.step(simulation, kDeltaTime);
        const auto stop = Clock::now();

        const double elapsedNs =
            std::chrono::duration<double, std::nano>(stop - start).count();
        if (!(elapsedNs > 0.0) || !std::isfinite(elapsedNs))
            throw std::runtime_error("Invalid growth elapsed time for " + workload.name);

        std::vector<std::uint8_t> rgba(
            static_cast<std::size_t>(workload.size) * workload.size * 4);
        for (int iteration = 0; iteration < kRenderWarmupIterations; ++iteration)
            engine.render(simulation, rgba.data(), workload.size * 4);
        const auto renderStart = Clock::now();
        for (int iteration = 0; iteration < kRenderMeasuredIterations; ++iteration)
            engine.render(simulation, rgba.data(), workload.size * 4);
        const auto renderStop = Clock::now();
        const double renderElapsedNs =
            std::chrono::duration<double, std::nano>(renderStop - renderStart).count();
        if (!(renderElapsedNs > 0.0) || !std::isfinite(renderElapsedNs))
            throw std::runtime_error("Invalid render elapsed time for " + workload.name);

        BlockResult result;
        result.variantIndex = variantIndex;
        result.orderPosition = orderPosition;
        result.elapsedNs = elapsedNs;
        result.renderElapsedNs = renderElapsedNs;
        result.actualThreads = actualThreads;
        result.snapshot = capture_snapshot(engine, simulation, workload);
        engine.destroy(simulation);
        return result;
    }
    catch (...)
    {
        engine.destroy(simulation);
        throw;
    }
}

void verify_block(const std::vector<BlockResult>& results,
                  const Workload& workload, int blockIndex)
{
    const BlockResult* serial = nullptr;
    for (const auto& result : results)
    {
        if (std::string(kVariants[result.variantIndex].name) == "serial")
        {
            serial = &result;
            break;
        }
    }
    if (!serial)
        throw std::runtime_error(workload.name + ": shuffled block omitted serial baseline");

    for (const auto& result : results)
    {
        if (&result == serial)
            continue;
        verify_same_snapshot(serial->snapshot, result.snapshot, workload,
                             kVariants[result.variantIndex].name, blockIndex);
    }
}

void write_header(std::ostream& output)
{
    output
        << "schema_version,workload,workload_type,size,grains_or_expected_nuclei,"
        << "seed,block_index,variant,requested_threads,actual_threads,order_seed,"
        << "order_position,warmup_blocks,measured_blocks,steps_per_sample,delta_time,"
        << "elapsed_ns,ns_per_step,steps_per_second,render_elapsed_ns,render_ns_per_frame,"
        << "final_time,coverage,nucleus_count,state_hash,state_verified,"
        << "compiler_id,compiler_version,cxx_standard,build_configuration,host_os,"
        << "architecture,hardware_threads,cpu_model,machine_name,source_revision,"
        << "openmp_version\n";
}

void write_sample(std::ostream& output, const RawSample& sample,
                  const HostMetadata& metadata)
{
    const Variant& variant = kVariants[sample.variantIndex];
    output << "2D-growth-render-v2,"
           << csv_escape(sample.workload.name) << ','
           << csv_escape(sample.workload.type) << ','
           << sample.workload.size << ','
           << sample.workload.grainsOrExpectedNuclei << ','
           << kInputSeed << ','
           << sample.blockIndex << ','
           << csv_escape(variant.name) << ','
           << variant.requestedThreads << ','
           << sample.actualThreads << ','
           << sample.orderSeed << ','
           << sample.orderPosition << ','
           << kWarmupBlocks << ','
           << kMeasuredBlocks << ','
           << kStepsPerSample << ','
           << std::setprecision(17) << kDeltaTime << ','
           << sample.elapsedNs << ','
           << sample.nsPerStep << ','
           << sample.stepsPerSecond << ','
           << sample.renderElapsedNs << ','
           << sample.renderNsPerFrame << ','
           << sample.finalTime << ','
           << sample.coverage << ','
           << sample.nucleusCount << ','
           << sample.stateHash << ','
           << "true" << ','
           << csv_escape(metadata.compilerId) << ','
           << csv_escape(metadata.compilerVersion) << ','
           << csv_escape(metadata.cxxStandard) << ','
           << csv_escape(metadata.buildConfiguration) << ','
           << csv_escape(metadata.hostOs) << ','
           << csv_escape(metadata.architecture) << ','
           << metadata.hardwareThreads << ','
           << csv_escape(metadata.cpuModel) << ','
           << csv_escape(metadata.machineName) << ','
           << csv_escape(metadata.sourceRevision) << ','
           << metadata.openMpVersion << '\n';
}

void run_workload(EngineApi& serialEngine, EngineApi& parallelEngine,
                  const Workload& workload, std::size_t workloadIndex,
                  std::ostream& output, const HostMetadata& metadata)
{
    const auto executeBlock = [&](int blockToken, int blockIndex, bool measured)
    {
        const std::uint64_t orderSeed = make_order_seed(workloadIndex, blockToken);
        const auto order = shuffled_variant_order(orderSeed);
        std::vector<BlockResult> results;
        results.reserve(order.size());

        for (std::size_t position = 0; position < order.size(); ++position)
        {
            const std::size_t variantIndex = order[position];
            EngineApi& engine = kVariants[variantIndex].parallel
                ? parallelEngine : serialEngine;
            results.push_back(run_variant(engine, workload, variantIndex,
                                           position));
        }

        verify_block(results, workload, blockIndex);

        if (measured)
        {
            // Emit only after every variant in this block has been checked
            // against the true serial library's complete final state.
            for (const auto& result : results)
            {
                RawSample sample;
                sample.workload = workload;
                sample.blockIndex = blockIndex;
                sample.variantIndex = result.variantIndex;
                sample.actualThreads = result.actualThreads;
                sample.orderSeed = orderSeed;
                sample.orderPosition = result.orderPosition;
                sample.elapsedNs = result.elapsedNs;
                sample.nsPerStep = result.elapsedNs / kStepsPerSample;
                sample.stepsPerSecond =
                    static_cast<double>(kStepsPerSample) * 1.0e9 / result.elapsedNs;
                sample.renderElapsedNs = result.renderElapsedNs;
                sample.renderNsPerFrame =
                    result.renderElapsedNs / kRenderMeasuredIterations;
                sample.finalTime = result.snapshot.finalTime;
                sample.coverage = result.snapshot.coverage;
                sample.nucleusCount = result.snapshot.nucleusCount;
                sample.stateHash = result.snapshot.hash;
                write_sample(output, sample, metadata);
            }
            output.flush();
        }
    };

    for (int warmup = 0; warmup < kWarmupBlocks; ++warmup)
        executeBlock(-1000 - warmup, 0, false);

    for (int block = 1; block <= kMeasuredBlocks; ++block)
        executeBlock(block, block, true);

    std::cerr << "Validated " << workload.name << " ("
              << kMeasuredBlocks << " measured blocks, "
              << kVariants.size() << " variants per block).\n";
}

std::vector<Workload> make_workloads()
{
    std::vector<Workload> workloads;
    for (const int size : {256, 512, 1024})
    {
        for (const int grains : {16, 64, 256})
        {
            workloads.push_back({
                "injected_" + std::to_string(size) + "_" + std::to_string(grains),
                "injected", size, grains, false
            });
        }
    }
    for (const int size : {256, 512, 1024})
    {
        for (const int expectedNuclei : {4, 16, 64})
        {
            workloads.push_back({
                "stochastic_" + std::to_string(size) + "_" +
                    std::to_string(expectedNuclei),
                "stochastic", size, expectedNuclei, true
            });
        }
    }
    return workloads;
}

void write_workload_run(EngineApi& serialEngine, EngineApi& parallelEngine,
                        const std::filesystem::path& rawPath)
{
    std::ofstream output(rawPath, std::ios::out | std::ios::trunc);
    if (!output)
        throw std::runtime_error("Could not open raw CSV: " + rawPath.string());

    const HostMetadata metadata = collect_metadata();
    write_header(output);

    const auto workloads = make_workloads();
    for (std::size_t index = 0; index < workloads.size(); ++index)
        run_workload(serialEngine, parallelEngine, workloads[index],
                     index, output, metadata);

    std::cerr << "Phase 2D Release benchmark capture complete: "
              << workloads.size() << " workloads, "
              << kMeasuredBlocks << " measured blocks, "
              << kVariants.size() << " variants.\n";
}

void run_self_test(EngineApi& serialEngine, EngineApi& parallelEngine)
{
    omp_set_dynamic(0);
    const Workload smoke{"smoke_injected_32_4", "injected", 32, 4, false};

    const BlockResult serial = run_variant(serialEngine, smoke, 0, 0);
    for (const int threads : {1, 2, 4})
    {
        const std::size_t variantIndex =
            threads == 1 ? 1U : (threads == 2 ? 2U : 3U);
        const BlockResult parallel =
            run_variant(parallelEngine, smoke, variantIndex, 1);
        verify_same_snapshot(serial.snapshot, parallel.snapshot,
                             smoke, kVariants[variantIndex].name, 1);
    }

    std::cout << "PASS: serial and OpenMP benchmark libraries load and produce "
                 "exactly matching smoke-test state.\n";
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 2)
            throw std::runtime_error(
                "Usage: MicrostructureCorePhase2DBenchmarks.exe <raw.csv>|--self-test");

        const std::filesystem::path executablePath =
            std::filesystem::absolute(std::filesystem::path(argv[0]));
        const std::filesystem::path outputDirectory = executablePath.parent_path();
        const auto serialPath =
            outputDirectory / MICROSTRUCTURECORE_PHASE2D_SERIAL_LIBRARY;
        const auto parallelPath =
            outputDirectory / MICROSTRUCTURECORE_PHASE2D_PARALLEL_LIBRARY;

        EngineApi serialEngine(serialPath);
        EngineApi parallelEngine(parallelPath);

        omp_set_dynamic(0);
        if (std::string(argv[1]) == "--self-test")
        {
            verify_openmp_thread_counts();
            run_self_test(serialEngine, parallelEngine);
            return 0;
        }

        verify_openmp_thread_counts();
        write_workload_run(serialEngine, parallelEngine, argv[1]);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Phase 2D benchmark failed: " << error.what() << '\n';
        return 1;
    }
}
