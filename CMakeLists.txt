cmake_minimum_required(VERSION 3.21)

cmake_policy(SET CMP0091 NEW)

project(MicrostructureStudio LANGUAGES C CXX)

# C++ Standard
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# MSVC Runtime
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY
        "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    )
endif()

# Default Build Configuration
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# .NET Configuration
find_program(DOTNET_EXECUTABLE NAMES dotnet REQUIRED)

set(MS_DOTNET_CONFIGURATION Release CACHE STRING "Managed configuration")
set(MS_DOTNET_RID win-x64 CACHE STRING "Runtime identifier")

# This application is always published self-contained. Do not make this a
# cache option: an old OFF value can otherwise survive CMake reconfiguration.

# Enable CTest for native verification
include(CTest)

# Native Engine
add_subdirectory(native)

# Managed Application
set(
    MANAGED_PROJECT
    "${CMAKE_SOURCE_DIR}/managed/MicrostructureStudio.csproj"
)

set(
    PUBLISH_DIR
    "${CMAKE_BINARY_DIR}/dotnet_publish"
)

# .NET Publish Target
add_custom_target(publish_dotnet
    COMMAND
        "${DOTNET_EXECUTABLE}" publish
        "${MANAGED_PROJECT}"
        --configuration "${MS_DOTNET_CONFIGURATION}"
        --runtime "${MS_DOTNET_RID}"
        --self-contained true
        -p:SelfContained=true
        -p:PublishSingleFile=true
        -p:IncludeNativeLibrariesForSelfExtract=true
        -p:IncludeAllContentForSelfExtract=true
        -p:EnableCompressionInSingleFile=true
        -p:UseAppHost=true
        -p:PublishTrimmed=false
        -o "${PUBLISH_DIR}"

    COMMAND
        "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:MicrostructureCore>"
        "${PUBLISH_DIR}/MicrostructureCore.dll"

    # Remove debugging symbols from the distributable publish directory.
    COMMAND
        "${CMAKE_COMMAND}"
        "-DPUBLISH_DIR=${PUBLISH_DIR}"
        -P "${CMAKE_SOURCE_DIR}/cmake/RemovePublishSymbols.cmake"

    DEPENDS
        MicrostructureCore

    VERBATIM
)
