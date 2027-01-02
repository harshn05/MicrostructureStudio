add_library(
    MicrostructureCore
    SHARED
        MicrostructureCore.cpp
        MicrostructureCore.h
)

target_compile_definitions(
    MicrostructureCore
    PRIVATE
        MICROSTRUCTURECORE_EXPORTS
)

# Output Configuration
set_target_properties(
    MicrostructureCore
    PROPERTIES
        PREFIX ""
        OUTPUT_NAME "MicrostructureCore"

        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/native_bin"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/native_bin"
        ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/native_lib"
)

# Compiler Options
if(MSVC)

    target_compile_options(
        MicrostructureCore
        PRIVATE
            /W4
            /permissive-
            /EHsc
    )

elseif(MINGW)

    target_compile_options(
        MicrostructureCore
        PRIVATE
            -Wall
            -Wextra
            -Wpedantic
    )

    target_link_options(
        MicrostructureCore
        PRIVATE
            -static
            -static-libgcc
            -static-libstdc++
    )

else()

    target_compile_options(
        MicrostructureCore
        PRIVATE
            -Wall
            -Wextra
            -Wpedantic
    )

endif()

# Standalone tests compile the production implementation with a test-only
# deterministic event seam. The shipped shared library remains unchanged.
if(BUILD_TESTING)
    add_executable(MicrostructureCoreTests EXCLUDE_FROM_ALL
        MicrostructureCore.cpp
        ${CMAKE_SOURCE_DIR}/tests/native/SimulationTests.cpp
        ${CMAKE_SOURCE_DIR}/tests/reference/ReferenceSolver.cpp
    )

    target_compile_definitions(MicrostructureCoreTests
        PRIVATE
            MICROSTRUCTURECORE_EXPORTS
            MICROSTRUCTURECORE_TESTING
    )

    target_include_directories(MicrostructureCoreTests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_SOURCE_DIR}/tests/reference
    )

    if(MSVC)
        target_compile_options(MicrostructureCoreTests PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME MicrostructureCore.DeterministicReference
             COMMAND MicrostructureCoreTests)

    # Run the same exhaustive deterministic reference suite with profiling
    # instrumentation enabled. This verifies instrumentation does not alter
    # simulation results or the production arithmetic path.
    add_executable(MicrostructureCoreProfileTests EXCLUDE_FROM_ALL
        MicrostructureCore.cpp
        ${CMAKE_SOURCE_DIR}/tests/native/SimulationTests.cpp
        ${CMAKE_SOURCE_DIR}/tests/reference/ReferenceSolver.cpp
    )
    target_compile_definitions(MicrostructureCoreProfileTests
        PRIVATE
            MICROSTRUCTURECORE_EXPORTS
            MICROSTRUCTURECORE_TESTING
            MICROSTRUCTURECORE_PROFILE
            MICROSTRUCTURECORE_BUILD_CONFIG="$<CONFIG>"
            MICROSTRUCTURECORE_SOURCE_REVISION="${MICROSTRUCTURECORE_SOURCE_REVISION}"
    )
    target_include_directories(MicrostructureCoreProfileTests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_SOURCE_DIR}/tests/reference
    )
    if(MSVC)
        target_compile_options(MicrostructureCoreProfileTests PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreProfileTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME MicrostructureCore.ProfileDeterministicReference
             COMMAND MicrostructureCoreProfileTests)

    # Compile the public header as C11, not C++, to enforce C ABI header
    # compatibility at build time.
    add_library(MicrostructureCoreCAbiHeaderCheck OBJECT
        ${CMAKE_SOURCE_DIR}/tests/native/CAbiHeaderCompile.c
    )
    target_include_directories(MicrostructureCoreCAbiHeaderCheck
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
    )
    add_dependencies(MicrostructureCoreTests MicrostructureCoreCAbiHeaderCheck)
endif()

# Explicit performance benchmark target; excluded from normal builds.
if(BUILD_TESTING)
    add_executable(MicrostructureCoreBenchmarks EXCLUDE_FROM_ALL
        MicrostructureCore.cpp
        ${CMAKE_SOURCE_DIR}/tests/benchmarks/NativeBenchmarks.cpp
    )

    execute_process(
        COMMAND git rev-parse --short=12 HEAD
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE MICROSTRUCTURECORE_SOURCE_REVISION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(NOT MICROSTRUCTURECORE_SOURCE_REVISION)
        set(MICROSTRUCTURECORE_SOURCE_REVISION "unavailable")
    endif()

    target_compile_definitions(MicrostructureCoreBenchmarks
        PRIVATE
            MICROSTRUCTURECORE_EXPORTS
            MICROSTRUCTURECORE_TESTING
            MICROSTRUCTURECORE_BUILD_CONFIG="$<CONFIG>"
            MICROSTRUCTURECORE_SOURCE_REVISION="${MICROSTRUCTURECORE_SOURCE_REVISION}"
    )

    target_include_directories(MicrostructureCoreBenchmarks
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
    )

    if(MSVC)
        target_compile_options(MicrostructureCoreBenchmarks PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreBenchmarks PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    option(MICROSTRUCTURECORE_REGISTER_BENCHMARK_TEST
           "Register the performance benchmark with CTest" OFF)
    if(MICROSTRUCTURECORE_REGISTER_BENCHMARK_TEST)
        add_test(NAME MicrostructureCore.PerformanceBaseline
                 COMMAND MicrostructureCoreBenchmarks)
    endif()
endif()


# Opt-in profiling build. Instrumentation is absent from the shipped library.
if(BUILD_TESTING)
    add_executable(MicrostructureCoreProfiler EXCLUDE_FROM_ALL
        MicrostructureCore.cpp
        ${CMAKE_SOURCE_DIR}/tests/profiling/NativeProfiler.cpp
    )

    target_compile_definitions(MicrostructureCoreProfiler
        PRIVATE
            MICROSTRUCTURECORE_EXPORTS
            MICROSTRUCTURECORE_TESTING
            MICROSTRUCTURECORE_PROFILE
            MICROSTRUCTURECORE_BUILD_CONFIG="$<CONFIG>"
            MICROSTRUCTURECORE_SOURCE_REVISION="${MICROSTRUCTURECORE_SOURCE_REVISION}"
    )

    target_include_directories(MicrostructureCoreProfiler
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
    )

    if(MSVC)
        target_compile_options(MicrostructureCoreProfiler PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreProfiler PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    # Same deterministic workload harness without profiling instrumentation.
    # Compare external wall-clock timings with MicrostructureCoreProfiler to
    # estimate the perturbation caused by profile-only counters and timers.
    add_executable(MicrostructureCoreProfilerBaseline EXCLUDE_FROM_ALL
        MicrostructureCore.cpp
        ${CMAKE_SOURCE_DIR}/tests/profiling/NativeProfiler.cpp
    )
    target_compile_definitions(MicrostructureCoreProfilerBaseline
        PRIVATE
            MICROSTRUCTURECORE_EXPORTS
            MICROSTRUCTURECORE_TESTING
            MICROSTRUCTURECORE_BUILD_CONFIG="$<CONFIG>"
            MICROSTRUCTURECORE_SOURCE_REVISION="${MICROSTRUCTURECORE_SOURCE_REVISION}"
    )
    target_include_directories(MicrostructureCoreProfilerBaseline
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
    )
    if(MSVC)
        target_compile_options(MicrostructureCoreProfilerBaseline
            PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreProfilerBaseline
            PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()


# Phase 0E: byte-exact rendering equivalence test.
if(BUILD_TESTING)
    add_executable(MicrostructureCoreRenderingTests EXCLUDE_FROM_ALL
        MicrostructureCore.cpp
        ${CMAKE_SOURCE_DIR}/tests/rendering/RenderingEquivalenceTests.cpp
    )
    target_compile_definitions(MicrostructureCoreRenderingTests
        PRIVATE MICROSTRUCTURECORE_EXPORTS MICROSTRUCTURECORE_TESTING)
    target_include_directories(MicrostructureCoreRenderingTests
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    if(MSVC)
        target_compile_options(MicrostructureCoreRenderingTests PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreRenderingTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME MicrostructureCore.RenderingEquivalence
             COMMAND MicrostructureCoreRenderingTests)
endif()

# Phase 0E: compare reference and experimental renderers on identical states.
if(BUILD_TESTING)
    add_executable(MicrostructureCoreRenderingBenchmarks EXCLUDE_FROM_ALL
        MicrostructureCore.cpp
        ${CMAKE_SOURCE_DIR}/tests/rendering/RenderingBenchmarks.cpp
    )
    target_compile_definitions(MicrostructureCoreRenderingBenchmarks
        PRIVATE MICROSTRUCTURECORE_EXPORTS MICROSTRUCTURECORE_TESTING)
    target_include_directories(MicrostructureCoreRenderingBenchmarks
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    if(MSVC)
        target_compile_options(MicrostructureCoreRenderingBenchmarks PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreRenderingBenchmarks PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()


# Phase 2C: isolated tests for conservative tile bounds and summary invariants.
# This target is test-only and does not compile or modify the production solver.
if(BUILD_TESTING)
    add_executable(MicrostructureCoreTilePruningSupportTests EXCLUDE_FROM_ALL
        ${CMAKE_SOURCE_DIR}/tests/spatial/TilePruningSupportTests.cpp
    )
    target_include_directories(MicrostructureCoreTilePruningSupportTests
        PRIVATE ${CMAKE_SOURCE_DIR}/tests/spatial
    )
    if(MSVC)
        target_compile_options(MicrostructureCoreTilePruningSupportTests
            PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreTilePruningSupportTests
            PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME MicrostructureCore.TilePruningSupport
             COMMAND MicrostructureCoreTilePruningSupportTests)
endif()


# Phase 2C.2: standalone kernel contract tests. These compile independently
# of MicrostructureCore.cpp and remain excluded from normal builds.
if(BUILD_TESTING)
    add_executable(MicrostructureCoreKernelBenchmarkTests EXCLUDE_FROM_ALL
        ${CMAKE_SOURCE_DIR}/tests/kernels/KernelBenchmarkKernels.cpp
        ${CMAKE_SOURCE_DIR}/tests/kernels/KernelBenchmarkTests.cpp
    )
    target_include_directories(MicrostructureCoreKernelBenchmarkTests
        PRIVATE ${CMAKE_SOURCE_DIR}/tests/kernels
    )
    if(MSVC)
        target_compile_options(MicrostructureCoreKernelBenchmarkTests
            PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreKernelBenchmarkTests
            PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME MicrostructureCore.KernelBenchmarkContracts
             COMMAND MicrostructureCoreKernelBenchmarkTests)

    # The Phase 2C.2 benchmark compiles only standalone test kernels. It does
    # not link or compile the production MicrostructureCore library.
    add_executable(MicrostructureCoreKernelBenchmarks EXCLUDE_FROM_ALL
        ${CMAKE_SOURCE_DIR}/tests/kernels/KernelBenchmarkKernels.cpp
        ${CMAKE_SOURCE_DIR}/tests/kernels/KernelBenchmarkMain.cpp
    )
    target_include_directories(MicrostructureCoreKernelBenchmarks
        PRIVATE ${CMAKE_SOURCE_DIR}/tests/kernels
    )
    target_compile_definitions(MicrostructureCoreKernelBenchmarks
        PRIVATE
            MICROSTRUCTURECORE_COMPILER_ID="${CMAKE_CXX_COMPILER_ID}"
            MICROSTRUCTURECORE_COMPILER_VERSION="${CMAKE_CXX_COMPILER_VERSION}"
            MICROSTRUCTURECORE_CXX_STANDARD="${CMAKE_CXX_STANDARD}"
            MICROSTRUCTURECORE_BUILD_CONFIG="$<CONFIG>"
            MICROSTRUCTURECORE_SOURCE_REVISION="${MICROSTRUCTURECORE_SOURCE_REVISION}"
    )
    if(MSVC)
        target_compile_options(MicrostructureCoreKernelBenchmarks
            PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreKernelBenchmarks
            PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

# Phase 2D: explicitly enabled experimental row-parallel growth correctness build.
# The shipped MicrostructureCore target above never links OpenMP or defines the
# experimental macro. This target compiles its own test-only engine executable.
option(MS_ENABLE_PHASE_2D_EXPERIMENT
       "Build the opt-in Phase 2D experimental row-parallel correctness target" OFF)
if(MS_ENABLE_PHASE_2D_EXPERIMENT)
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR
            "MS_ENABLE_PHASE_2D_EXPERIMENT requires BUILD_TESTING=ON")
    endif()

    find_package(OpenMP COMPONENTS CXX)
    if(NOT OpenMP_CXX_FOUND)
        message(FATAL_ERROR
            "Phase 2D experiment requested, but this C++ toolchain has no usable OpenMP support. "
            "Normal MicrostructureCore builds remain available with MS_ENABLE_PHASE_2D_EXPERIMENT=OFF.")
    endif()

    add_executable(MicrostructureCoreParallelTests EXCLUDE_FROM_ALL
        MicrostructureCore.cpp
        ${CMAKE_SOURCE_DIR}/tests/native/SimulationTests.cpp
        ${CMAKE_SOURCE_DIR}/tests/reference/ReferenceSolver.cpp
    )
    target_compile_definitions(MicrostructureCoreParallelTests
        PRIVATE
            MICROSTRUCTURECORE_EXPORTS
            MICROSTRUCTURECORE_TESTING
            MICROSTRUCTURECORE_PROFILE
            MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
    )
    target_include_directories(MicrostructureCoreParallelTests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_SOURCE_DIR}/tests/reference
    )
    target_link_libraries(MicrostructureCoreParallelTests
        PRIVATE OpenMP::OpenMP_CXX
    )
    if(MSVC)
        target_compile_options(MicrostructureCoreParallelTests
            PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreParallelTests
            PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME MicrostructureCore.Phase2DParallelReference
             COMMAND MicrostructureCoreParallelTests)
    set_tests_properties(MicrostructureCore.Phase2DParallelReference
        PROPERTIES ENVIRONMENT "OMP_DYNAMIC=FALSE;OMP_NUM_THREADS=1")
endif()


# Phase 2D Stage 2: opt-in, uninstrumented serial/OpenMP solver comparison.
# Both engine variants are isolated shared libraries loaded by one benchmark
# process, allowing randomized interleaving without process-startup timing bias.
option(MS_ENABLE_PHASE_2D_BENCHMARK
       "Build the opt-in serial versus OpenMP growth and rendering benchmark" OFF)
if(MS_ENABLE_PHASE_2D_BENCHMARK)
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR
            "MS_ENABLE_PHASE_2D_BENCHMARK requires BUILD_TESTING=ON")
    endif()

    find_package(OpenMP COMPONENTS CXX)
    if(NOT OpenMP_CXX_FOUND)
        message(FATAL_ERROR
            "Phase 2D benchmark requested, but this C++ toolchain has no usable OpenMP support.")
    endif()

    set(PHASE_2D_BENCHMARK_OUTPUT_DIR
        "${CMAKE_BINARY_DIR}/phase2d-benchmark-bin")

    add_library(MicrostructureCorePhase2DSerial SHARED
        MicrostructureCore.cpp
        MicrostructureCore.h
    )
    target_compile_definitions(MicrostructureCorePhase2DSerial
        PRIVATE
            MICROSTRUCTURECORE_EXPORTS
            MICROSTRUCTURECORE_TESTING
    )
    if(MSVC)
        target_compile_options(MicrostructureCorePhase2DSerial
            PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCorePhase2DSerial
            PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    set_target_properties(MicrostructureCorePhase2DSerial PROPERTIES
        PREFIX ""
        OUTPUT_NAME "MicrostructureCorePhase2DSerial"
        RUNTIME_OUTPUT_DIRECTORY "${PHASE_2D_BENCHMARK_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${PHASE_2D_BENCHMARK_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY "${PHASE_2D_BENCHMARK_OUTPUT_DIR}"
    )

    add_library(MicrostructureCorePhase2DParallel SHARED
        MicrostructureCore.cpp
        MicrostructureCore.h
    )
    target_compile_definitions(MicrostructureCorePhase2DParallel
        PRIVATE
            MICROSTRUCTURECORE_EXPORTS
            MICROSTRUCTURECORE_TESTING
            MICROSTRUCTURECORE_USE_OPENMP
    )
    target_link_libraries(MicrostructureCorePhase2DParallel
        PRIVATE OpenMP::OpenMP_CXX
    )
    if(MSVC)
        target_compile_options(MicrostructureCorePhase2DParallel
            PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCorePhase2DParallel
            PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    set_target_properties(MicrostructureCorePhase2DParallel PROPERTIES
        PREFIX ""
        OUTPUT_NAME "MicrostructureCorePhase2DParallel"
        RUNTIME_OUTPUT_DIRECTORY "${PHASE_2D_BENCHMARK_OUTPUT_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${PHASE_2D_BENCHMARK_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY "${PHASE_2D_BENCHMARK_OUTPUT_DIR}"
    )

    add_executable(MicrostructureCorePhase2DBenchmarks EXCLUDE_FROM_ALL
        ${CMAKE_SOURCE_DIR}/tests/phase2d/Phase2DBenchmark.cpp
    )
    target_include_directories(MicrostructureCorePhase2DBenchmarks
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_compile_definitions(MicrostructureCorePhase2DBenchmarks
        PRIVATE
            MICROSTRUCTURECORE_TESTING
            "MICROSTRUCTURECORE_PHASE2D_SERIAL_LIBRARY=\"$<TARGET_FILE_NAME:MicrostructureCorePhase2DSerial>\""
            "MICROSTRUCTURECORE_PHASE2D_PARALLEL_LIBRARY=\"$<TARGET_FILE_NAME:MicrostructureCorePhase2DParallel>\""
            "MICROSTRUCTURECORE_COMPILER_ID=\"${CMAKE_CXX_COMPILER_ID}\""
            "MICROSTRUCTURECORE_COMPILER_VERSION=\"${CMAKE_CXX_COMPILER_VERSION}\""
            "MICROSTRUCTURECORE_CXX_STANDARD=\"${CMAKE_CXX_STANDARD}\""
            "MICROSTRUCTURECORE_BUILD_CONFIG=\"$<CONFIG>\""
            "MICROSTRUCTURECORE_SOURCE_REVISION=\"${MICROSTRUCTURECORE_SOURCE_REVISION}\""
    )
    target_link_libraries(MicrostructureCorePhase2DBenchmarks
        PRIVATE
            OpenMP::OpenMP_CXX
            ${CMAKE_DL_LIBS}
    )
    if(MSVC)
        target_compile_options(MicrostructureCorePhase2DBenchmarks
            PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCorePhase2DBenchmarks
            PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    set_target_properties(MicrostructureCorePhase2DBenchmarks PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${PHASE_2D_BENCHMARK_OUTPUT_DIR}"
    )
    add_dependencies(MicrostructureCorePhase2DBenchmarks
        MicrostructureCorePhase2DSerial
        MicrostructureCorePhase2DParallel
    )

    add_test(NAME MicrostructureCore.Phase2DBenchmarkContracts
        COMMAND MicrostructureCorePhase2DBenchmarks --self-test)
    set_tests_properties(MicrostructureCore.Phase2DBenchmarkContracts
        PROPERTIES ENVIRONMENT "OMP_DYNAMIC=FALSE;OMP_NUM_THREADS=1")
endif()

# Opt-in OpenMP rendering integration. The production shared library remains
# serial by default; enabling this option links the OpenMP runtime into that library.
option(MS_ENABLE_OPENMP_KERNELS
       "Enable OpenMP rendering in MicrostructureCore and build its correctness tests" OFF)
if(MS_ENABLE_OPENMP_KERNELS)
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR "MS_ENABLE_OPENMP_KERNELS requires BUILD_TESTING=ON")
    endif()

    find_package(OpenMP REQUIRED COMPONENTS CXX)

    target_compile_definitions(MicrostructureCore
        PRIVATE MICROSTRUCTURECORE_USE_OPENMP
    )

    target_link_libraries(MicrostructureCore
        PRIVATE OpenMP::OpenMP_CXX
    )

    add_executable(MicrostructureCoreOpenMPTests EXCLUDE_FROM_ALL
        MicrostructureCore.cpp
        ${CMAKE_SOURCE_DIR}/tests/native/SimulationTests.cpp
        ${CMAKE_SOURCE_DIR}/tests/reference/ReferenceSolver.cpp
    )
    target_compile_definitions(MicrostructureCoreOpenMPTests
        PRIVATE
            MICROSTRUCTURECORE_EXPORTS
            MICROSTRUCTURECORE_TESTING
            MICROSTRUCTURECORE_PROFILE
            MICROSTRUCTURECORE_USE_OPENMP
            MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
    )
    target_include_directories(MicrostructureCoreOpenMPTests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_SOURCE_DIR}/tests/reference
    )
    target_link_libraries(MicrostructureCoreOpenMPTests
        PRIVATE OpenMP::OpenMP_CXX
    )
    if(MSVC)
        target_compile_options(MicrostructureCoreOpenMPTests
            PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreOpenMPTests
            PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME MicrostructureCore.OpenMPDeterministicReference
             COMMAND MicrostructureCoreOpenMPTests)
    set_tests_properties(MicrostructureCore.OpenMPDeterministicReference
        PROPERTIES ENVIRONMENT "OMP_DYNAMIC=FALSE;OMP_NUM_THREADS=4")

    add_executable(MicrostructureCoreOpenMPRenderingTests EXCLUDE_FROM_ALL
        MicrostructureCore.cpp
        ${CMAKE_SOURCE_DIR}/tests/rendering/RenderingEquivalenceTests.cpp
    )
    target_compile_definitions(MicrostructureCoreOpenMPRenderingTests
        PRIVATE
            MICROSTRUCTURECORE_EXPORTS
            MICROSTRUCTURECORE_TESTING
            MICROSTRUCTURECORE_USE_OPENMP
    )
    target_include_directories(MicrostructureCoreOpenMPRenderingTests
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(MicrostructureCoreOpenMPRenderingTests
        PRIVATE OpenMP::OpenMP_CXX
    )
    if(MSVC)
        target_compile_options(MicrostructureCoreOpenMPRenderingTests
            PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(MicrostructureCoreOpenMPRenderingTests
            PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME MicrostructureCore.OpenMPRenderingEquivalence
             COMMAND MicrostructureCoreOpenMPRenderingTests)
    set_tests_properties(MicrostructureCore.OpenMPRenderingEquivalence
        PROPERTIES ENVIRONMENT "OMP_DYNAMIC=FALSE;OMP_NUM_THREADS=4")
endif()
