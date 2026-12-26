#include "KernelBenchmarkKernels.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numeric>
#include <set>
#include <stdexcept>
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

bool close(double actual, double expected, double tolerance = 1e-13)
{
    return std::abs(actual - expected) <=
        tolerance * std::max({1.0, std::abs(actual), std::abs(expected)});
}

bool close_relative(double actual, double expected, double tolerance = 1e-13)
{
    const double scale = std::max(std::abs(actual), std::abs(expected));
    return scale == 0.0 || std::abs(actual - expected) <= tolerance * scale;
}

template <typename Function>
void check_throws_invalid_argument(Function&& function, const std::string& message)
{
    try
    {
        function();
        check(false, message + ": expected std::invalid_argument");
    }
    catch (const std::invalid_argument&)
    {
    }
    catch (...)
    {
        check(false, message + ": unexpected exception type");
    }
}

void check_arithmetic_kernels()
{
    using namespace kernel_benchmarks;

    const std::vector<GeometryInput> geometry = {
        {0.5, 0.5, 0.0, 0.0},
        {3.5, 4.5, 1.5, 1.5},
        {-0.5, 0.25, 0.5, -0.25},
        {2.0000000001, -3.0, 2.0, -3.0}
    };

    std::vector<double> distances(geometry.size(), -1.0);
    compute_squared_distances(geometry.data(), geometry.size(), distances.data());

    for (std::size_t i = 0; i < geometry.size(); ++i)
    {
        const double dx = geometry[i].pixel_x - geometry[i].grain_x;
        const double dy = geometry[i].pixel_y - geometry[i].grain_y;
        const double expected = dx * dx + dy * dy;
        check(close(distances[i], expected),
              "squared distance matches scalar reference at input " + std::to_string(i));
    }
    check(close(distances[0], 0.5), "squared distance includes diagonal pixel-centre offset");
    check(close(distances[1], 13.0), "squared distance uses both coordinate components");
    const double near_zero_dx = geometry[3].pixel_x - geometry[3].grain_x;
    const double near_zero_expected = near_zero_dx * near_zero_dx;
    check(distances[3] > 0.0 && close_relative(distances[3], near_zero_expected),
          "squared distance retains a near-zero displacement");

    std::vector<double> roots(distances.size(), -1.0);
    compute_square_roots(distances.data(), distances.size(), roots.data());
    for (std::size_t i = 0; i < distances.size(); ++i)
    {
        check(close(roots[i], std::sqrt(distances[i])),
              "square root matches scalar reference at input " + std::to_string(i));
    }

    const std::vector<ArrivalInput> arrival_inputs = {
        {0.5, 0.0, 1.0, 1.0},
        {13.0, 0.2, 2.0, 2.0},
        {1.25, 0.4, 0.25, 2.0},
        {0.0, 0.5, 100.0, 0.5}
    };
    std::vector<double> arrivals(arrival_inputs.size(), -1.0);
    compute_arrival_times(arrival_inputs.data(), arrival_inputs.size(), arrivals.data());
    for (std::size_t i = 0; i < arrival_inputs.size(); ++i)
    {
        const auto& input = arrival_inputs[i];
        const double expected = input.birth +
            std::sqrt(input.distance_squared) / input.velocity;
        check(close(arrivals[i], expected),
              "arrival transform matches scalar reference at input " + std::to_string(i));
    }

    const std::vector<GrowthInput> growth_inputs = {
        {0.5, 0.5, 0.0, 0.0, 0.0, 1.0, 1.0},
        {5.5, 0.5, 0.0, 0.0, 0.0, 1.0, 1.0},
        {0.5, 0.5, 2.0, 0.0, 0.5, 2.0, 0.5},
        {4.0, 4.0, 4.0, 4.0, 0.25, 3.0, 0.25}
    };
    std::vector<double> growth_arrivals(growth_inputs.size(), -1.0);
    std::vector<std::uint8_t> reached(growth_inputs.size(), 0xFF);
    evaluate_growth_candidates(
        growth_inputs.data(), growth_inputs.size(),
        growth_arrivals.data(), reached.data());

    for (std::size_t i = 0; i < growth_inputs.size(); ++i)
    {
        const auto& input = growth_inputs[i];
        const double dx = input.pixel_x - input.grain_x;
        const double dy = input.pixel_y - input.grain_y;
        const double distance_squared = dx * dx + dy * dy;
        const double expected_arrival = input.birth +
            std::sqrt(distance_squared) / input.velocity;
        const std::uint8_t expected_reached =
            expected_arrival <= input.observation_time ? 1 : 0;
        check(close(growth_arrivals[i], expected_arrival),
              "combined growth arrival matches scalar reference at input " + std::to_string(i));
        check(reached[i] == expected_reached,
              "combined growth eligibility matches scalar reference at input " + std::to_string(i));
    }

    check(reached[0] == 1, "candidate at observation-time boundary is reached");
    check(reached[1] == 0, "candidate after observation time is not reached");
    check(reached[3] == 1, "zero-distance candidate at birth time is reached");

    // Zero-count calls are documented no-ops and permit null pointers.
    compute_squared_distances(nullptr, 0, nullptr);
    compute_square_roots(nullptr, 0, nullptr);
    compute_arrival_times(nullptr, 0, nullptr);
    evaluate_growth_candidates(nullptr, 0, nullptr, nullptr);
}

void check_ownership_kernels()
{
    using namespace kernel_benchmarks;
    const double infinity = std::numeric_limits<double>::infinity();

    const std::vector<double> initial_arrival = {infinity, 3.0, 4.0, 2.0};
    const std::vector<int> initial_owner = {-1, 7, 8, 9};
    const std::vector<OwnershipCandidate> unique_candidates = {
        {0, 2.0, 4},
        {1, 3.0, 5}, // Strict tie: must not replace.
        {2, 3.5, 6},
        {3, 2.5, 7}  // Later arrival: must not replace.
    };

    std::vector<double> compare_arrival = initial_arrival;
    const std::vector<int> compare_owner = initial_owner;
    const std::size_t matches = count_ownership_matches(
        compare_arrival.data(), unique_candidates.data(), unique_candidates.size());
    check(matches == 2, "compare-only kernel counts strict improvements");
    check(compare_arrival == initial_arrival,
          "compare-only kernel does not modify arrival values");
    check(compare_owner == initial_owner,
          "compare-only control leaves owner values unchanged");

    std::vector<double> applied_arrival = initial_arrival;
    std::vector<int> applied_owner = initial_owner;
    const std::size_t updates = apply_ownership_updates(
        applied_owner.data(), applied_arrival.data(),
        unique_candidates.data(), unique_candidates.size());
    check(updates == 2, "ownership update kernel counts successful updates");
    check(applied_arrival[0] == 2.0 && applied_owner[0] == 4,
          "ownership update writes arrival and owner for an untransformed pixel");
    check(applied_arrival[1] == 3.0 && applied_owner[1] == 7,
          "strict equality leaves existing owner unchanged");
    check(applied_arrival[2] == 3.5 && applied_owner[2] == 6,
          "earlier arrival replaces current owner");
    check(applied_arrival[3] == 2.0 && applied_owner[3] == 9,
          "later arrival leaves current owner unchanged");

    const std::vector<OwnershipCandidate> duplicate_candidates = {
        {0, 1.5, 10},
        {0, 1.5, 11}, // Equal arrival after the first update: strict tie.
        {0, 2.0, 12},
        {0, 1.0, 13}
    };
    std::vector<double> duplicate_arrival = {2.0};
    std::vector<int> duplicate_owner = {3};
    const std::size_t duplicate_updates = apply_ownership_updates(
        duplicate_owner.data(), duplicate_arrival.data(),
        duplicate_candidates.data(), duplicate_candidates.size());
    check(duplicate_updates == 2,
          "sequential ownership updates handle repeated indices and strict ties");
    check(duplicate_arrival[0] == 1.0 && duplicate_owner[0] == 13,
          "sequential ownership updates retain the earliest arrival");

    // With duplicate indices, compare-only candidates each see the unchanged
    // input state. This is intentionally different from sequential updates.
    std::vector<double> duplicate_compare_arrival = {2.0};
    const std::size_t duplicate_matches = count_ownership_matches(
        duplicate_compare_arrival.data(),
        duplicate_candidates.data(), duplicate_candidates.size());
    check(duplicate_matches == 3,
          "compare-only duplicate candidates are independently compared to original state");

    count_ownership_matches(nullptr, nullptr, 0);
    apply_ownership_updates(nullptr, nullptr, nullptr, 0);
}

bool has_unique_in_domain_indices(
    const std::vector<std::size_t>& indices,
    std::size_t width,
    std::size_t height)
{
    if (indices.size() > width * height)
        return false;

    std::set<std::size_t> unique;
    for (const std::size_t index : indices)
    {
        if (index >= width * height || !unique.insert(index).second)
            return false;
    }
    return true;
}

void check_index_generators()
{
    using namespace kernel_benchmarks;

    constexpr std::size_t width = 32;
    constexpr std::size_t height = 16;
    constexpr std::size_t count = 100;

    const auto contiguous = make_contiguous_indices(width, height, count);
    check(contiguous.size() == count, "contiguous pattern has requested candidate count");
    check(has_unique_in_domain_indices(contiguous, width, height),
          "contiguous pattern indices are unique and in-domain");
    for (std::size_t i = 0; i < contiguous.size(); ++i)
        check(contiguous[i] == i, "contiguous pattern is row-major and increasing");

    const auto row_spans = make_row_span_indices(width, height, count, 8, 8);
    check(row_spans.size() == count, "row-span pattern has requested candidate count");
    check(has_unique_in_domain_indices(row_spans, width, height),
          "row-span pattern indices are unique and in-domain");
    check(std::is_sorted(row_spans.begin(), row_spans.end()),
          "row-span pattern is in increasing row-major order");
    check(std::adjacent_find(row_spans.begin(), row_spans.end()) == row_spans.end(),
          "row-span pattern contains no duplicate adjacent indices");

    bool observed_gap = false;
    for (std::size_t i = 1; i < row_spans.size(); ++i)
    {
        if (row_spans[i] != row_spans[i - 1] + 1)
            observed_gap = true;
    }
    check(observed_gap, "row-span pattern contains gaps between horizontal spans");

    const auto permuted_a = make_permuted_indices(row_spans, 0x2C2BEEF);
    const auto permuted_b = make_permuted_indices(row_spans, 0x2C2BEEF);
    check(permuted_a == permuted_b, "permutation is deterministic for a fixed seed");
    check(permuted_a.size() == row_spans.size(),
          "permutation preserves candidate count");
    check(has_unique_in_domain_indices(permuted_a, width, height),
          "permuted indices remain unique and in-domain");

    auto sorted_permuted = permuted_a;
    auto sorted_original = row_spans;
    std::sort(sorted_permuted.begin(), sorted_permuted.end());
    std::sort(sorted_original.begin(), sorted_original.end());
    check(sorted_permuted == sorted_original,
          "permutation preserves the exact row-span index set");

    const auto different_seed = make_permuted_indices(row_spans, 0x2C2CAFE);
    check(different_seed != permuted_a,
          "different order seed changes this non-trivial index sequence");

    check_throws_invalid_argument(
        [] { (void)make_contiguous_indices(0, 8, 0); },
        "zero-width domain is rejected");
    check_throws_invalid_argument(
        [] { (void)make_contiguous_indices(4, 4, 17); },
        "candidate count above domain area is rejected");
    check_throws_invalid_argument(
        [] { (void)make_row_span_indices(4, 2, 3, 1, 3); },
        "candidate count above row-span capacity is rejected");
    check_throws_invalid_argument(
        [] { (void)make_row_span_indices(8, 8, 1, 0, 1); },
        "zero span width is rejected");
}

void check_ownership_workload_generation()
{
    using namespace kernel_benchmarks;

    constexpr std::size_t pixel_count = 256;
    constexpr std::size_t candidate_count = 64;
    constexpr std::uint64_t seed = 12345;
    const auto indices = make_row_span_indices(16, 16, candidate_count, 4, 4);

    const std::vector<unsigned int> fractions = {0, 25, 50, 100};
    for (const unsigned int fraction : fractions)
    {
        const OwnershipWorkload workload =
            make_ownership_workload(pixel_count, indices, fraction, seed);
        const OwnershipWorkload repeated =
            make_ownership_workload(pixel_count, indices, fraction, seed);

        const std::size_t expected =
            candidate_count * static_cast<std::size_t>(fraction) / 100;
        check(workload.expected_updates == expected,
              "workload reports the exact requested update count");
        check(workload.candidates.size() == candidate_count,
              "workload preserves candidate count");
        check(workload.initial_owner.size() == pixel_count &&
              workload.initial_arrival.size() == pixel_count,
              "workload allocates full-domain owner and arrival arrays");
        check(workload.candidates.size() == repeated.candidates.size(),
              "fixed-seed workload preserves candidate count");

        std::vector<double> compare_arrival = workload.initial_arrival;
        const std::size_t compare_matches = count_ownership_matches(
            compare_arrival.data(), workload.candidates.data(),
            workload.candidates.size());
        check(compare_matches == expected,
              "compare-only kernel observes the exact requested update fraction");
        check(compare_arrival == workload.initial_arrival,
              "compare-only workload measurement leaves initial arrivals unchanged");

        std::vector<int> actual_owner = workload.initial_owner;
        std::vector<double> actual_arrival = workload.initial_arrival;
        const std::size_t actual_updates = apply_ownership_updates(
            actual_owner.data(), actual_arrival.data(),
            workload.candidates.data(), workload.candidates.size());
        check(actual_updates == expected,
              "sequential update kernel performs the exact requested update count");

        std::vector<std::uint8_t> touched(pixel_count, 0);
        for (std::size_t i = 0; i < workload.candidates.size(); ++i)
        {
            const auto& candidate = workload.candidates[i];
            touched[candidate.pixel_index] = 1;
            const bool should_update = candidate.arrival_time == 0.5;
            check(candidate.pixel_index == indices[i],
                  "workload preserves input candidate traversal order");
            check(candidate.owner_id == static_cast<int>(i + 1),
                  "workload assigns deterministic candidate owner IDs");
            check(actual_arrival[candidate.pixel_index] ==
                      (should_update ? 0.5 : 1.0),
                  "workload produces the expected final arrival value");
            check(actual_owner[candidate.pixel_index] ==
                      (should_update ? candidate.owner_id : -1),
                  "workload produces the expected final owner ID");

            check(candidate.pixel_index == repeated.candidates[i].pixel_index &&
                  candidate.arrival_time == repeated.candidates[i].arrival_time &&
                  candidate.owner_id == repeated.candidates[i].owner_id,
                  "fixed seed reproduces the exact candidate workload");
        }

        for (std::size_t i = 0; i < pixel_count; ++i)
        {
            if (touched[i] == 0)
            {
                check(actual_owner[i] == -1 && actual_arrival[i] == 1.0,
                      "untouched domain pixels retain initial owner and arrival");
            }
        }
    }

    const auto half_a = make_ownership_workload(pixel_count, indices, 50, seed);
    const auto half_b = make_ownership_workload(pixel_count, indices, 50, seed + 1);
    bool different_selection = false;
    for (std::size_t i = 0; i < candidate_count; ++i)
    {
        if (half_a.candidates[i].arrival_time != half_b.candidates[i].arrival_time)
            different_selection = true;
    }
    check(different_selection,
          "different seeds change the selected update positions");

    check_throws_invalid_argument(
        [&] { (void)make_ownership_workload(0, indices, 25, seed); },
        "zero-sized ownership domain is rejected");
    check_throws_invalid_argument(
        [&] { (void)make_ownership_workload(pixel_count, {}, 25, seed); },
        "empty ownership candidate set is rejected");
    check_throws_invalid_argument(
        [&] {
            (void)make_ownership_workload(
                pixel_count, make_contiguous_indices(16, 16, 62), 25, seed);
        },
        "candidate count not divisible by four is rejected");
    check_throws_invalid_argument(
        [&] { (void)make_ownership_workload(pixel_count, indices, 10, seed); },
        "unsupported update fraction is rejected");
    check_throws_invalid_argument(
        [&] {
            (void)make_ownership_workload(
                pixel_count, std::vector<std::size_t>{1, 1, 2, 3}, 25, seed);
        },
        "duplicate ownership target indices are rejected");
    check_throws_invalid_argument(
        [&] {
            (void)make_ownership_workload(
                pixel_count, std::vector<std::size_t>{1, 2, 3, 256}, 25, seed);
        },
        "out-of-domain ownership target index is rejected");
}

} // namespace

int main()
{
    check_arithmetic_kernels();
    check_ownership_kernels();
    check_index_generators();
    check_ownership_workload_generation();

    if (failures == 0)
    {
        std::cout << "All isolated kernel contract tests passed.\n";
        return 0;
    }

    std::cerr << failures << " isolated kernel contract test(s) failed.\n";
    return 1;
}
