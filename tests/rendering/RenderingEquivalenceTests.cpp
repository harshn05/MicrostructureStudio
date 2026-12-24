#include "../../native/MicrostructureCore.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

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

void run_case(const std::string& name, int width, int height,
              const std::vector<std::array<double, 4>>& events,
              double observation_time)
{
    MS_Simulation sim = ms_create(width, height, 42);
    check(sim != nullptr, name + ": simulation allocation");
    if (!sim)
        return;

    ms_set_parameters(sim, 0.0, 1.0, 1.0);
    for (const auto& e : events)
        check(ms_test_add_grain(sim, e[0], e[1], e[2], e[3]) >= 0,
              name + ": grain injection");

    double remaining = observation_time;
    while (remaining > 0.0)
    {
        const double dt = remaining > 0.25 ? 0.25 : remaining;
        ms_step(sim, dt);
        remaining -= dt;
    }

    const int stride = width * 4 + 13;
    const std::size_t bytes = static_cast<std::size_t>(stride) * height;
    std::vector<std::uint8_t> reference(bytes, 0xA5);
    std::vector<std::uint8_t> candidate(bytes, 0xA5);

    ms_render_rgba(sim, reference.data(), stride);
    ms_test_render_row_pointer(sim, candidate.data(), stride);

    std::size_t mismatches = 0;
    for (std::size_t i = 0; i < bytes; ++i)
        if (reference[i] != candidate[i])
            ++mismatches;

    check(mismatches == 0,
          name + ": RGBA byte mismatch count = " + std::to_string(mismatches));
    ms_destroy(sim);
}
}

int main()
{
    run_case("empty", 13, 9, {}, 1.0);
    run_case("single grain", 17, 11, {{4.2, 5.3, 0.0, 1.0}}, 3.0);
    run_case("overlapping grains", 31, 23,
             {{4.0, 11.0, 0.0, 1.0}, {25.0, 11.0, 0.2, 1.8},
              {15.0, 3.0, 0.4, 0.9}}, 5.0);
    run_case("domain corners", 19, 15,
             {{0.0, 0.0, 0.0, 1.0}, {18.99, 14.99, 0.1, 1.2}}, 4.0);
    run_case("non-square and padded stride", 37, 12,
             {{2.0, 6.0, 0.0, 1.1}, {30.0, 3.0, 0.3, 1.5}}, 4.0);

    if (failures)
    {
        std::cerr << failures << " rendering assertion(s) failed.\n";
        return 1;
    }
    std::cout << "All reference/candidate RGBA bytes match.\n";
    return 0;
}
