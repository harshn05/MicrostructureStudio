#include "../../native/MicrostructureCore.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <stdexcept>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;

double milliseconds(Clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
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

void run_case(int size, int grain_count)
{
    MS_Simulation sim = ms_create(size, size, 12345);
    if (!sim)
        throw std::runtime_error("Could not create benchmark simulation");

    try
    {
        ms_set_parameters(sim, 0.0, 1.0, 1.0);
        add_grid_grains(sim, size, size, grain_count);

        std::vector<double> step_times;
        step_times.reserve(4);
        for (int i = 0; i < 4; ++i)
        {
            const auto start = Clock::now();
            ms_step(sim, 0.25);
            step_times.push_back(milliseconds(Clock::now() - start));
        }

        std::vector<std::uint8_t> rgba(
            static_cast<std::size_t>(size) * size * 4);
        constexpr int render_iterations = 20;
        const auto render_start = Clock::now();
        for (int i = 0; i < render_iterations; ++i)
            ms_render_rgba(sim, rgba.data(), size * 4);
        const double render_total =
            milliseconds(Clock::now() - render_start);

        const double state_mib =
            static_cast<double>(size) * size *
            (sizeof(int) + sizeof(double)) / (1024.0 * 1024.0);
        const double buffer_mib =
            static_cast<double>(rgba.size()) / (1024.0 * 1024.0);

        std::cout << size << "x" << size << ","
                  << grain_count << ","
                  << std::fixed << std::setprecision(3)
                  << step_times[0] << ","
                  << step_times[1] << ","
                  << step_times[2] << ","
                  << step_times[3] << ","
                  << render_total / render_iterations << ","
                  << state_mib << ","
                  << buffer_mib << ","
                  << ms_get_coverage(sim) << "\n";
    }
    catch (...)
    {
        ms_destroy(sim);
        throw;
    }

    ms_destroy(sim);
}
}

int main()
{
    try
    {
        std::cout << "size,grains,step1_ms,step2_ms,step3_ms,step4_ms,"
                     "render_ms,state_mib,rgba_buffer_mib,coverage\n";

        for (const int size : {256, 512, 1024})
            for (const int grains : {16, 64, 256})
                run_case(size, grains);

        std::cout << "Benchmark complete. Results are observational, not pass/fail thresholds.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << "\n";
        return 1;
    }
}
