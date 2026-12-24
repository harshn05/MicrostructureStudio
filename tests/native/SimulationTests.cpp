#include "../reference/ReferenceSolver.h"
#include "../../native/MicrostructureCore.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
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

void compare_case(const std::string& name, int width, int height,
                  const std::vector<reference::GrainEvent>& events,
                  double observation_time)
{
    MS_Simulation sim = ms_create(width, height, 1234);
    check(sim != nullptr, name + ": simulation allocation");
    if (!sim)
        return;

    ms_set_parameters(sim, 0.0, 1.0, 1.0);

    bool injected = true;
    for (const auto& event : events)
    {
        if (ms_test_add_grain(sim, event.x, event.y,
                              event.birth, event.velocity) < 0)
        {
            injected = false;
            break;
        }
    }
    check(injected, name + ": deterministic event injection");

    double remaining = observation_time;
    while (remaining > 0.0)
    {
        const double interval = remaining > 0.25 ? 0.25 : remaining;
        ms_step(sim, interval);
        remaining -= interval;
    }

    const auto expected = reference::solve(width, height, events, observation_time);
    int actual_transformed = 0;

    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const std::size_t index = static_cast<std::size_t>(y) * width + x;
            const int actual_owner = ms_test_get_owner(sim, x, y);
            const double actual_arrival = ms_test_get_arrival(sim, x, y);
            const auto& reference_pixel = expected.pixels[index];

            check(actual_owner == reference_pixel.owner,
                  name + ": owner mismatch at (" + std::to_string(x) +
                  "," + std::to_string(y) + ")");

            if (reference_pixel.owner >= 0)
            {
                ++actual_transformed;
                check(std::isfinite(actual_arrival) &&
                      std::abs(actual_arrival - reference_pixel.arrival) <= 1e-12,
                      name + ": arrival mismatch at (" + std::to_string(x) +
                      "," + std::to_string(y) + ")");
            }
            else
            {
                check(std::isinf(actual_arrival),
                      name + ": untransformed pixel must retain infinite arrival");
            }
        }
    }

    check(actual_transformed == expected.transformed_pixels,
          name + ": transformed pixel count");
    check(ms_test_get_transformed_pixels(sim) == expected.transformed_pixels,
          name + ": production historical coverage count");

    ms_destroy(sim);
}
}

void check_late_arrival_does_not_replace_earlier_arrival()
{
    MS_Simulation sim = ms_create(9, 5, 7);
    check(sim != nullptr, "replacement assertion: simulation allocation");
    if (!sim)
        return;

    ms_set_parameters(sim, 0.0, 1.0, 1.0);
    check(ms_test_add_grain(sim, 2.0, 2.0, 0.0, 0.5) == 0,
          "replacement assertion: slow grain injection");
    check(ms_test_add_grain(sim, 6.0, 2.0, 0.0, 2.0) == 1,
          "replacement assertion: fast grain injection");

    double remaining = 3.25;
    while (remaining > 0.0)
    {
        const double interval = remaining > 0.25 ? 0.25 : remaining;
        ms_step(sim, interval);
        remaining -= interval;
    }

    // Pixel centre (3.5, 2.5): the fast grain arrives first even though
    // the slow grain is processed first on every simulation step.
    check(ms_test_get_owner(sim, 3, 2) == 1,
          "replacement assertion: earliest arrival must own the pixel");

    ms_destroy(sim);
}

int main()
{
    std::cerr << "[RUN] no events" << std::endl;
    compare_case("no events", 5, 4, {}, 1.0);

    std::cerr << "[RUN] single nucleus" << std::endl;
    compare_case("single nucleus", 7, 6,
                 {{2.25, 2.75, 0.0, 1.0}}, 3.0);

    std::cerr << "[RUN] event born inside interval" << std::endl;
    compare_case("event born inside interval", 7, 6,
                 {{2.25, 2.75, 0.4, 1.0}}, 2.0);

    std::cerr << "[RUN] event after observation" << std::endl;
    compare_case("event after observation", 5, 5,
                 {{2.5, 2.5, 2.0, 1.0}}, 1.0);

    std::cerr << "[RUN] overlapping unequal velocities" << std::endl;
    compare_case("overlapping unequal velocities", 11, 9,
                 {{2.0, 4.0, 0.0, 1.0},
                  {8.0, 4.0, 0.2, 1.7},
                  {5.0, 1.0, 0.6, 0.8}}, 5.0);

    std::cerr << "[RUN] domain edges and corners" << std::endl;
    compare_case("domain edges and corners", 8, 7,
                 {{0.0, 0.0, 0.0, 1.0},
                  {7.999, 6.999, 0.1, 1.2}}, 4.0);

    std::cerr << "[RUN] later fast grain replaces ownership" << std::endl;
    compare_case("later fast grain replaces ownership", 9, 5,
                 {{2.0, 2.0, 0.0, 0.5},
                  {6.0, 2.0, 0.0, 2.0}}, 4.0);

    std::cerr << "[RUN] explicit ownership replacement" << std::endl;
    check_late_arrival_does_not_replace_earlier_arrival();

    std::cerr << "[RUN] exact tie keeps first event" << std::endl;
    compare_case("exact tie keeps first event", 5, 3,
                 {{1.5, 1.5, 0.0, 1.0},
                  {3.5, 1.5, 0.0, 1.0}}, 3.0);

    if (failures != 0)
    {
        std::cerr << failures << " test assertion(s) failed.\n";
        return 1;
    }

    std::cout << "All deterministic reference comparisons passed.\n";
    return 0;
}
