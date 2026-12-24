#include "../../native/MicrostructureCore.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;
constexpr int warmups = 5;
constexpr int iterations = 40;
constexpr int measured_runs = 9;

double ms(Clock::duration d)
{
    return std::chrono::duration<double, std::milli>(d).count();
}

struct Stats { double median, minimum, maximum; };

Stats summarize(std::vector<double> v)
{
    std::sort(v.begin(), v.end());
    const auto n = v.size();
    return {n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2.0,
            v.front(), v.back()};
}

void inject(MS_Simulation sim, int size, int count)
{
    const int columns = std::max(1, static_cast<int>(std::ceil(std::sqrt(count))));
    const int rows = (count + columns - 1) / columns;
    for (int i = 0; i < count; ++i)
    {
        const int col = i % columns, row = i / columns;
        if (ms_test_add_grain(sim, (col + 0.5) * size / columns,
                              (row + 0.5) * size / rows, 0.0,
                              12.0 + i % 7) < 0)
            throw std::runtime_error("grain injection failed");
    }
}

void print(const Stats& s)
{
    std::cout << s.median << ',' << s.minimum << ',' << s.maximum;
}

void run_case(int size, int grains)
{
    MS_Simulation sim = ms_create(size, size, 12345);
    if (!sim) throw std::runtime_error("simulation allocation failed");
    ms_set_parameters(sim, 0.0, 1.0, 1.0);
    inject(sim, size, grains);
    for (int i = 0; i < 4; ++i) ms_step(sim, 0.25);

    const int stride = size * 4;
    std::vector<std::uint8_t> a(static_cast<std::size_t>(stride) * size);
    std::vector<std::uint8_t> b(a.size());

    auto reference = [&] { ms_render_rgba(sim, a.data(), stride); };
    auto candidate = [&] { ms_test_render_row_pointer(sim, b.data(), stride); };

    for (int i = 0; i < warmups; ++i) { reference(); candidate(); }
    if (a != b)
        throw std::runtime_error("RGBA mismatch: refusing to benchmark a non-equivalent candidate");

    std::vector<double> refTimes, candidateTimes;
    for (int run = 0; run < measured_runs; ++run)
    {
        auto measure = [](auto&& fn) {
            const auto start = Clock::now();
            for (int i = 0; i < iterations; ++i) fn();
            return ms(Clock::now() - start) / iterations;
        };
        if (run % 2 == 0) {
            refTimes.push_back(measure(reference));
            candidateTimes.push_back(measure(candidate));
        } else {
            candidateTimes.push_back(measure(candidate));
            refTimes.push_back(measure(reference));
        }
    }

    const auto rs = summarize(refTimes), cs = summarize(candidateTimes);
    std::cout << size << "x" << size << ',' << grains << ','
              << std::fixed << std::setprecision(4);
    print(rs); std::cout << ',';
    print(cs); std::cout << ','
        << (rs.median > 0.0 ? (rs.median - cs.median) / rs.median * 100.0 : 0.0)
        << "\n";
    ms_destroy(sim);
}
}

int main()
{
    try
    {
        std::cout << "size,grains,reference_median_ms,reference_min_ms,reference_max_ms,"
                     "candidate_median_ms,candidate_min_ms,candidate_max_ms,"
                     "candidate_improvement_percent\n";
        for (int size : {256, 512, 1024})
            for (int grains : {16, 64, 256})
                run_case(size, grains);
        std::cout << "Rendering comparison complete. Positive improvement means candidate is faster.\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Benchmark failed: " << e.what() << "\n";
        return 1;
    }
}
