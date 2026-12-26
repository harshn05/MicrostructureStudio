#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace kernel_benchmarks
{

// Input records are immutable during kernel execution. When count is non-zero,
// all input and output pointers passed to a kernel must reference at least
// count valid elements. A zero count is a no-op and permits null pointers.
struct GeometryInput
{
    double pixel_x;
    double pixel_y;
    double grain_x;
    double grain_y;
};

struct ArrivalInput
{
    double distance_squared;
    double birth;
    double velocity;
    double observation_time;
};

struct GrowthInput
{
    double pixel_x;
    double pixel_y;
    double grain_x;
    double grain_y;
    double birth;
    double velocity;
    double observation_time;
};

struct OwnershipCandidate
{
    std::size_t pixel_index;
    double arrival_time;
    int owner_id;
};

// Computes dx*dx + dy*dy using pixel-minus-grain coordinate differences,
// matching the production growth expression order.
void compute_squared_distances(
    const GeometryInput* inputs,
    std::size_t count,
    double* output) noexcept;

void compute_square_roots(
    const double* distance_squared,
    std::size_t count,
    double* output) noexcept;

// Computes birth + sqrt(distance_squared) / velocity.
void compute_arrival_times(
    const ArrivalInput* inputs,
    std::size_t count,
    double* output) noexcept;

// Evaluates the production-style coordinate, distance, arrival and observation
// time expressions. reached_output receives exactly 0 or 1 for each candidate.
void evaluate_growth_candidates(
    const GrowthInput* inputs,
    std::size_t count,
    double* arrival_output,
    std::uint8_t* reached_output) noexcept;

// Counts candidates whose arrival would strictly improve the supplied
// unchanged arrival array. This is a compare-only control: duplicate pixel
// indices are each compared with the original value, not with prior candidates.
std::size_t count_ownership_matches(
    const double* arrival,
    const OwnershipCandidate* candidates,
    std::size_t count) noexcept;

// Applies candidates sequentially using the strict production rule:
// candidate.arrival_time < arrival[candidate.pixel_index].
// Candidate indices must be in range and owner IDs must be non-negative.
std::size_t apply_ownership_updates(
    int* owner,
    double* arrival,
    const OwnershipCandidate* candidates,
    std::size_t count) noexcept;

// Deterministic input helpers. Dimensions must be positive and candidate_count
// must not exceed width*height. The row-span generator emits increasing,
// unique row-major indices from horizontal spans separated by gaps. It throws
// std::invalid_argument when the requested count cannot be represented.
std::vector<std::size_t> make_contiguous_indices(
    std::size_t width,
    std::size_t height,
    std::size_t candidate_count);

std::vector<std::size_t> make_row_span_indices(
    std::size_t width,
    std::size_t height,
    std::size_t candidate_count,
    std::size_t span_width,
    std::size_t gap_width);

// Returns a deterministic permutation of the input sequence. Values and
// multiplicities are preserved. The caller records the seed used.
std::vector<std::size_t> make_permuted_indices(
    const std::vector<std::size_t>& indices,
    std::uint64_t seed);

// Prepares a deterministic ownership workload outside the timed region.
// pixel_count is the full owner/arrival array length. indices must be
// non-empty, unique, in-domain, and have a count divisible by four.
// update_fraction_percent must be exactly 0, 25, 50, or 100. The seed
// selects which candidate positions improve the initial arrival values.
// Initial owner/arrival values are -1/1.0; improving candidates use 0.5,
// non-improving candidates use 1.5. Candidate order matches indices order.
struct OwnershipWorkload
{
    std::vector<int> initial_owner;
    std::vector<double> initial_arrival;
    std::vector<OwnershipCandidate> candidates;
    std::size_t expected_updates;
};

OwnershipWorkload make_ownership_workload(
    std::size_t pixel_count,
    const std::vector<std::size_t>& indices,
    unsigned int update_fraction_percent,
    std::uint64_t seed);

} // namespace kernel_benchmarks
