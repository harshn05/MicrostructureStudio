#include "KernelBenchmarkKernels.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>

namespace kernel_benchmarks
{
namespace
{

std::size_t checked_domain_area(std::size_t width, std::size_t height)
{
    if (width == 0 || height == 0)
        throw std::invalid_argument("Kernel benchmark domain dimensions must be positive.");

    if (width > std::numeric_limits<std::size_t>::max() / height)
        throw std::invalid_argument("Kernel benchmark domain area overflows size_t.");

    return width * height;
}

void validate_candidate_count(std::size_t area, std::size_t candidate_count)
{
    if (candidate_count > area)
        throw std::invalid_argument("Candidate count exceeds the domain area.");
}

std::uint64_t bounded_random(std::mt19937_64& generator, std::uint64_t bound) noexcept
{
    // Rejection sampling avoids modulo bias while keeping the permutation
    // independent of standard-library shuffle/distribution implementations.
    const std::uint64_t threshold = (std::uint64_t{0} - bound) % bound;
    for (;;)
    {
        const std::uint64_t value = generator();
        if (value >= threshold)
            return value % bound;
    }
}

} // namespace

void compute_squared_distances(
    const GeometryInput* inputs,
    std::size_t count,
    double* output) noexcept
{
    for (std::size_t i = 0; i < count; ++i)
    {
        const double dx = inputs[i].pixel_x - inputs[i].grain_x;
        const double dy = inputs[i].pixel_y - inputs[i].grain_y;
        output[i] = dx * dx + dy * dy;
    }
}

void compute_square_roots(
    const double* distance_squared,
    std::size_t count,
    double* output) noexcept
{
    for (std::size_t i = 0; i < count; ++i)
        output[i] = std::sqrt(distance_squared[i]);
}

void compute_arrival_times(
    const ArrivalInput* inputs,
    std::size_t count,
    double* output) noexcept
{
    for (std::size_t i = 0; i < count; ++i)
    {
        output[i] = inputs[i].birth +
            std::sqrt(inputs[i].distance_squared) / inputs[i].velocity;
    }
}

void evaluate_growth_candidates(
    const GrowthInput* inputs,
    std::size_t count,
    double* arrival_output,
    std::uint8_t* reached_output) noexcept
{
    for (std::size_t i = 0; i < count; ++i)
    {
        const double dx = inputs[i].pixel_x - inputs[i].grain_x;
        const double dy = inputs[i].pixel_y - inputs[i].grain_y;
        const double distance_squared = dx * dx + dy * dy;
        const double arrival_time = inputs[i].birth +
            std::sqrt(distance_squared) / inputs[i].velocity;

        arrival_output[i] = arrival_time;
        reached_output[i] = arrival_time <= inputs[i].observation_time ? 1 : 0;
    }
}

std::size_t count_ownership_matches(
    const double* arrival,
    const OwnershipCandidate* candidates,
    std::size_t count) noexcept
{
    std::size_t matches = 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        if (candidates[i].arrival_time < arrival[candidates[i].pixel_index])
            ++matches;
    }
    return matches;
}

std::size_t apply_ownership_updates(
    int* owner,
    double* arrival,
    const OwnershipCandidate* candidates,
    std::size_t count) noexcept
{
    std::size_t updates = 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        const std::size_t pixel_index = candidates[i].pixel_index;
        if (candidates[i].arrival_time < arrival[pixel_index])
        {
            arrival[pixel_index] = candidates[i].arrival_time;
            owner[pixel_index] = candidates[i].owner_id;
            ++updates;
        }
    }
    return updates;
}

std::vector<std::size_t> make_contiguous_indices(
    std::size_t width,
    std::size_t height,
    std::size_t candidate_count)
{
    const std::size_t area = checked_domain_area(width, height);
    validate_candidate_count(area, candidate_count);

    std::vector<std::size_t> indices(candidate_count);
    std::iota(indices.begin(), indices.end(), std::size_t{0});
    return indices;
}

std::vector<std::size_t> make_row_span_indices(
    std::size_t width,
    std::size_t height,
    std::size_t candidate_count,
    std::size_t span_width,
    std::size_t gap_width)
{
    const std::size_t area = checked_domain_area(width, height);
    validate_candidate_count(area, candidate_count);

    if (span_width == 0)
        throw std::invalid_argument("Row-span width must be positive.");

    if (gap_width > std::numeric_limits<std::size_t>::max() - span_width)
        throw std::invalid_argument("Row-span stride overflows size_t.");

    const std::size_t stride = span_width + gap_width;
    std::vector<std::size_t> indices;
    indices.reserve(candidate_count);

    for (std::size_t y = 0; y < height && indices.size() < candidate_count; ++y)
    {
        const std::size_t row_offset = y * width;
        for (std::size_t x = 0; x < width && indices.size() < candidate_count;)
        {
            const std::size_t span_end = x + std::min(span_width, width - x);
            for (std::size_t span_x = x;
                 span_x < span_end && indices.size() < candidate_count;
                 ++span_x)
            {
                indices.push_back(row_offset + span_x);
            }

            if (stride > width - x)
                break;
            x += stride;
        }
    }

    if (indices.size() != candidate_count)
    {
        throw std::invalid_argument(
            "Requested candidate count exceeds the capacity of the row-span pattern.");
    }

    return indices;
}

std::vector<std::size_t> make_permuted_indices(
    const std::vector<std::size_t>& indices,
    std::uint64_t seed)
{
    std::vector<std::size_t> result = indices;
    std::mt19937_64 generator(seed);

    // Explicit Fisher-Yates with a specified bounded-integer mapping makes
    // the generated order stable across standard-library implementations
    // that provide the standardized mt19937_64 engine.
    for (std::size_t remaining = result.size(); remaining > 1; --remaining)
    {
        const auto bound = static_cast<std::uint64_t>(remaining);
        const std::size_t selected =
            static_cast<std::size_t>(bounded_random(generator, bound));
        std::swap(result[remaining - 1], result[selected]);
    }

    return result;
}

OwnershipWorkload make_ownership_workload(
    std::size_t pixel_count,
    const std::vector<std::size_t>& indices,
    unsigned int update_fraction_percent,
    std::uint64_t seed)
{
    if (pixel_count == 0)
        throw std::invalid_argument("Ownership workload pixel count must be positive.");

    if (indices.empty())
        throw std::invalid_argument("Ownership workload requires at least one candidate.");

    if (indices.size() % 4 != 0)
    {
        throw std::invalid_argument(
            "Ownership workload candidate count must be divisible by four.");
    }

    if (indices.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw std::invalid_argument("Ownership workload exceeds the owner ID range.");

    std::size_t expected_updates = 0;
    switch (update_fraction_percent)
    {
    case 0:
        expected_updates = 0;
        break;
    case 25:
        expected_updates = indices.size() / 4;
        break;
    case 50:
        expected_updates = indices.size() / 2;
        break;
    case 100:
        expected_updates = indices.size();
        break;
    default:
        throw std::invalid_argument(
            "Ownership update fraction must be 0, 25, 50, or 100 percent.");
    }

    std::vector<std::uint8_t> seen(pixel_count, 0);
    for (const std::size_t index : indices)
    {
        if (index >= pixel_count)
            throw std::invalid_argument("Ownership workload index is outside the domain.");
        if (seen[index] != 0)
            throw std::invalid_argument("Ownership workload indices must be unique.");
        seen[index] = 1;
    }

    std::vector<std::size_t> positions(indices.size());
    std::iota(positions.begin(), positions.end(), std::size_t{0});
    const std::vector<std::size_t> shuffled_positions =
        make_permuted_indices(positions, seed);

    std::vector<std::uint8_t> will_update(indices.size(), 0);
    for (std::size_t i = 0; i < expected_updates; ++i)
        will_update[shuffled_positions[i]] = 1;

    OwnershipWorkload workload;
    workload.initial_owner.assign(pixel_count, -1);
    workload.initial_arrival.assign(pixel_count, 1.0);
    workload.candidates.reserve(indices.size());
    workload.expected_updates = expected_updates;

    for (std::size_t i = 0; i < indices.size(); ++i)
    {
        workload.candidates.push_back({
            indices[i],
            will_update[i] != 0 ? 0.5 : 1.5,
            static_cast<int>(i + 1)
        });
    }

    return workload;
}

} // namespace kernel_benchmarks
