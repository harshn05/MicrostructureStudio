#include "MicrostructureCore.h"

#include <algorithm>
#ifdef MICROSTRUCTURECORE_PROFILE
#include <chrono>
#endif
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>
#if defined(MICROSTRUCTURECORE_USE_OPENMP) || defined(MICROSTRUCTURECORE_OPENMP_RENDER)
#include <omp.h>
#endif

namespace
{

struct Grain
{
    double x;
    double y;
    double birth;
    double v;

    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
};

struct Sim
{
    int w;
    int h;

    double t = 0.0;
    double rate = 0.000012;
    double vmin = 35.0;
    double vmax = 65.0;

    std::mt19937 rng;
    double nextEventTime = 0.0;
    bool eventClockInitialized = false;

    std::vector<Grain> grains;
    std::vector<int> owner;
    std::vector<double> arrival;

    // Number of pixels that have been assigned to a grain at least once.
    std::size_t transformedPixels = 0;

#ifdef MICROSTRUCTURECORE_PROFILE
    mutable MS_ProfileMetrics profile{};
#endif

    Sim(int W, int H, unsigned seed)
        : w(W), h(H), rng(seed), owner(static_cast<std::size_t>(W) * H, -1),
          arrival(static_cast<std::size_t>(W) * H, std::numeric_limits<double>::infinity())
    {
    }

    void reset(unsigned seed)
    {
        t = 0.0;
        grains.clear();

        std::fill(owner.begin(), owner.end(), -1);
        std::fill(arrival.begin(), arrival.end(), std::numeric_limits<double>::infinity());

        transformedPixels = 0;

        rng.seed(seed);
        nextEventTime = 0.0;
        eventClockInitialized = false;
    }

    double coverage() const
    {
        if (owner.empty())
            return 0.0;

        return static_cast<double>(transformedPixels) / static_cast<double>(owner.size());
    }

    // Availability is evaluated using the same pixel-centre convention as
    // grain ownership. A candidate nucleus may only be born in a pixel whose
    // centre has not yet been reached by any existing grain at the candidate
    // birth time.
    bool pixel_available_at(int x, int y, double time) const
    {
        const double px = static_cast<double>(x) + 0.5;
        const double py = static_cast<double>(y) + 0.5;

        for (const auto& grain : grains)
        {
            if (time <= grain.birth)
                continue;

            const double radius = (time - grain.birth) * grain.v;
            const double dx = px - grain.x;
            const double dy = py - grain.y;
            if (dx * dx + dy * dy <= radius * radius)
                return false;
        }

        return true;
    }

    void step(double dt)
    {
        if (!std::isfinite(dt) || dt <= 0.0)
            return;

        dt = std::min(dt, 0.25);

        const double old = t;
        const double now = t + dt;
        if (!std::isfinite(now) || now <= old)
            return;

#ifdef MICROSTRUCTURECORE_PROFILE
        const auto nucleationStart = std::chrono::steady_clock::now();
#endif
        // Generate candidates from a homogeneous upper-bound Poisson stream
        // at rate J * A_total, then thin each candidate by testing whether its
        // sampled pixel is still available at the candidate birth time.
        // Therefore the accepted intensity is J * A_available(t), in
        // nuclei / pixel^2 / second. Candidate positions are uniform over the
        // domain; rejected candidates do not create grains.
        //
        // Candidate draw order: inter-arrival, x, y, then (only if accepted)
        // velocity and hue. Keep this order stable for reproducibility.
        const double totalArea = static_cast<double>(w) * static_cast<double>(h);
        const double candidateRate = rate * totalArea;
        if (candidateRate > 0.0 && std::isfinite(candidateRate))
        {
            std::exponential_distribution<double> interArrival(candidateRate);
            std::uniform_real_distribution<double> xd(0.0, static_cast<double>(w));
            std::uniform_real_distribution<double> yd(0.0, static_cast<double>(h));
            std::uniform_real_distribution<double> vd(vmin, vmax);
            std::uniform_real_distribution<double> hd(0.0, 360.0);

            if (!eventClockInitialized)
            {
                nextEventTime = interArrival(rng);
                eventClockInitialized = true;
            }

            while (nextEventTime <= now)
            {
                const double birth = nextEventTime;
                const double xPosition = xd(rng);
                const double yPosition = yd(rng);
                const int pixelX = std::clamp(static_cast<int>(xPosition), 0, w - 1);
                const int pixelY = std::clamp(static_cast<int>(yPosition), 0, h - 1);

                if (pixel_available_at(pixelX, pixelY, birth))
                {
                    const double velocity = vd(rng);
                    const double hue = hd(rng);

                    const double c = 0.95 * 0.68;
                    const double x = c * (1.0 - std::abs(std::fmod(hue / 60.0, 2.0) - 1.0));
                    const double m = 0.95 - c;

                    double R = 0.0;
                    double G = 0.0;
                    double B = 0.0;

                    if (hue < 60.0)
                    {
                        R = c;
                        G = x;
                    }
                    else if (hue < 120.0)
                    {
                        R = x;
                        G = c;
                    }
                    else if (hue < 180.0)
                    {
                        G = c;
                        B = x;
                    }
                    else if (hue < 240.0)
                    {
                        G = x;
                        B = c;
                    }
                    else if (hue < 300.0)
                    {
                        R = x;
                        B = c;
                    }
                    else
                    {
                        R = c;
                        B = x;
                    }

                    const auto toByte = [m](double value)
                    {
                        return static_cast<std::uint8_t>(
                            std::clamp((value + m) * 255.0, 0.0, 255.0));
                    };

                    grains.push_back({xPosition, yPosition, birth, velocity,
                                      toByte(R), toByte(G), toByte(B)});
                }

                const double interval = interArrival(rng);
                const double followingEvent = nextEventTime + interval;
                if (!std::isfinite(followingEvent) || followingEvent <= nextEventTime)
                {
                    // Stop rather than loop forever if floating-point time can
                    // no longer represent a strictly later candidate.
                    nextEventTime = std::numeric_limits<double>::infinity();
                    break;
                }
                nextEventTime = followingEvent;
            }
        }

#ifdef MICROSTRUCTURECORE_PROFILE
        profile.nucleation_nanoseconds += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - nucleationStart).count());
        const auto growthStart = std::chrono::steady_clock::now();
#endif

        // Re-evaluate every grain's reached disk at the observation time.
        // This deliberately avoids incremental annulus boundary gaps: the
        // earliest-arrival field is a direct function of the event stream and
        // observation time, not of the sequence of dt partitions.
        for (std::size_t id = 0; id < grains.size(); ++id)
        {
            const auto& grain = grains[id];
#ifdef MICROSTRUCTURECORE_PROFILE
            ++profile.grains_visited;
            if (now <= grain.birth)
            {
                ++profile.grains_skipped_before_birth;
                continue;
            }
            const auto grainSetupStart = std::chrono::steady_clock::now();
#else
            if (now <= grain.birth)
                continue;
#endif

            const double outerRadius = (now - grain.birth) * grain.v;
            const int x0 = std::max(0, static_cast<int>(std::floor(
                std::max(-static_cast<double>(w), grain.x - outerRadius))));
            const int x1 = std::min(w - 1, static_cast<int>(std::ceil(
                std::min(2.0 * w, grain.x + outerRadius))));
            const int y0 = std::max(0, static_cast<int>(std::floor(
                std::max(-static_cast<double>(h), grain.y - outerRadius))));
            const int y1 = std::min(h - 1, static_cast<int>(std::ceil(
                std::min(2.0 * h, grain.y + outerRadius))));

            const double radiusSquared = outerRadius * outerRadius;
#ifdef MICROSTRUCTURECORE_PROFILE
            profile.grain_setup_nanoseconds += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - grainSetupStart).count());
            if (x0 <= x1 && y0 <= y1)
            {
                ++profile.nonempty_bounding_boxes;
                profile.bounding_box_pixels +=
                    static_cast<std::uint64_t>(x1 - x0 + 1) *
                    static_cast<std::uint64_t>(y1 - y0 + 1);
            }
#endif
            // Profile the complete row/chord and candidate traversal per grain.
#ifdef MICROSTRUCTURECORE_PROFILE
            std::uint64_t localRowsVisited = 0;
            std::uint64_t localRowsRejectedVertical = 0;
            std::uint64_t localRowsWithCandidateSpans = 0;
            std::uint64_t localRowScanPixels = 0;
            std::uint64_t localAnnulusPixels = 0;
            std::uint64_t localArrivalEvaluations = 0;
            std::uint64_t localOwnershipComparisons = 0;
            std::uint64_t localOwnershipUpdates = 0;
            const auto growthTraversalStart = std::chrono::steady_clock::now();
#endif
#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
            // Every y iteration owns a disjoint row in owner[] and arrival[].
            // Keep grains serial; reduce shared scalar counters after this grain.
            std::size_t localTransformedPixels = 0;
#ifdef MICROSTRUCTURECORE_PROFILE
#pragma omp parallel for schedule(static) reduction(+:localTransformedPixels, localRowsVisited, localRowsRejectedVertical, localRowsWithCandidateSpans, localRowScanPixels, localAnnulusPixels, localArrivalEvaluations, localOwnershipComparisons, localOwnershipUpdates)
#else
#pragma omp parallel for schedule(static) reduction(+:localTransformedPixels)
#endif
#endif
            for (int y = y0; y <= y1; ++y)
            {
#ifdef MICROSTRUCTURECORE_PROFILE
                ++localRowsVisited;
#endif
                const double dy = static_cast<double>(y) + 0.5 - grain.y;
                const double dySquared = dy * dy;
                if (dySquared > radiusSquared)
                {
#ifdef MICROSTRUCTURECORE_PROFILE
                    ++localRowsRejectedVertical;
#endif
                    continue;
                }

                // Restrict this row to a conservative chord of the reached
                // circle. Keep a one-pixel safety margin on both sides; the
                // exact distance test below remains authoritative, so the
                // bounds can only add candidates, never remove valid pixels.
                const double halfWidth = std::sqrt(radiusSquared - dySquared);
                const double left = grain.x - halfWidth - 0.5;
                const double right = grain.x + halfWidth - 0.5;
                const double boundedLeft = std::clamp(left, -1.0, static_cast<double>(w));
                const double boundedRight = std::clamp(right, -1.0, static_cast<double>(w));
                const int rowX0 = std::max(x0,
                    std::max(0, static_cast<int>(std::floor(boundedLeft)) - 1));
                const int rowX1 = std::min(x1,
                    std::min(w - 1, static_cast<int>(std::ceil(boundedRight)) + 1));
#ifdef MICROSTRUCTURECORE_PROFILE
                if (rowX0 <= rowX1)
                    ++localRowsWithCandidateSpans;
#endif

                for (int x = rowX0; x <= rowX1; ++x)
                {
#ifdef MICROSTRUCTURECORE_PROFILE
                    ++localRowScanPixels;
#endif
                    const double dx = static_cast<double>(x) + 0.5 - grain.x;
                    const double distanceSquared = dx * dx + dySquared;
                    if (distanceSquared > radiusSquared)
                        continue;

#ifdef MICROSTRUCTURECORE_PROFILE
                    ++localAnnulusPixels;
#endif
                    const double arrivalTime = grain.birth + std::sqrt(distanceSquared) / grain.v;
#ifdef MICROSTRUCTURECORE_PROFILE
                    ++localArrivalEvaluations;
#endif
                    if (arrivalTime > now)
                        continue;

                    const std::size_t pixel = static_cast<std::size_t>(y) * w + x;
#ifdef MICROSTRUCTURECORE_PROFILE
                    ++localOwnershipComparisons;
#endif
                    if (arrivalTime < arrival[pixel])
                    {
#ifdef MICROSTRUCTURECORE_PROFILE
                        ++localOwnershipUpdates;
#endif
                        if (owner[pixel] == -1)
                        {
#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
                            ++localTransformedPixels;
#else
                            ++transformedPixels;
#endif
                        }

                        arrival[pixel] = arrivalTime;
                        owner[pixel] = static_cast<int>(id);
                    }
                }
            }
#ifdef MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL
            // The per-row increments are private reduction values, avoiding
            // races while preserving the existing monotonic transformed count.
            transformedPixels += localTransformedPixels;
#endif
#ifdef MICROSTRUCTURECORE_PROFILE
            profile.rows_visited += localRowsVisited;
            profile.rows_rejected_vertical += localRowsRejectedVertical;
            profile.rows_with_candidate_spans += localRowsWithCandidateSpans;
            profile.row_scan_pixels += localRowScanPixels;
            profile.annulus_pixels += localAnnulusPixels;
            profile.arrival_evaluations += localArrivalEvaluations;
            profile.ownership_comparisons += localOwnershipComparisons;
            profile.ownership_updates += localOwnershipUpdates;
            profile.growth_traversal_nanoseconds += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - growthTraversalStart).count());
#endif
        }

#ifdef MICROSTRUCTURECORE_PROFILE
        profile.growth_nanoseconds += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - growthStart).count());
#endif
        t = now;
    }

    // Optimized row-pointer renderer, promoted after byte-exact equivalence
    // and repeatable benchmark improvements. The reference stays available
    // for regression tests only.
    void render_optimized(std::uint8_t* dst, int stride) const
    {
        if (!dst || stride < w * 4 ||
            static_cast<std::size_t>(stride) >
                std::numeric_limits<std::size_t>::max() / static_cast<std::size_t>(h))
            return;
#ifdef MICROSTRUCTURECORE_PROFILE
        const auto renderStart = std::chrono::steady_clock::now();
#endif
#ifdef MICROSTRUCTURECORE_OPENMP_RENDER
        std::uint64_t localRenderPixels = 0;
        std::uint64_t localRenderEdgePixels = 0;
#pragma omp parallel for schedule(static) reduction(+:localRenderPixels, localRenderEdgePixels)
#else
        // Serial fallback keeps the default native library free of OpenMP.
#endif
        for (int y = 0; y < h; ++y)
        {
            const int* current = owner.data() + static_cast<std::size_t>(y) * w;
            const int* previous = y > 0 ? current - w : nullptr;
            const int* next = y + 1 < h ? current + w : nullptr;
            auto* output = dst + static_cast<std::size_t>(y) * stride;

            for (int x = 0; x < w; ++x)
            {
#ifdef MICROSTRUCTURECORE_PROFILE
#ifdef MICROSTRUCTURECORE_OPENMP_RENDER
                ++localRenderPixels;
#else
                ++profile.render_pixels;
#endif
#endif
                const int grainId = current[x];
                std::uint8_t r = 17;
                std::uint8_t g = 21;
                std::uint8_t b = 29;

                if (grainId >= 0)
                {
                    const bool edge =
                        (x > 0 && current[x - 1] != grainId) ||
                        (x + 1 < w && current[x + 1] != grainId) ||
                        (previous && previous[x] != grainId) ||
                        (next && next[x] != grainId);

                    if (edge)
                    {
#ifdef MICROSTRUCTURECORE_PROFILE
#ifdef MICROSTRUCTURECORE_OPENMP_RENDER
                        ++localRenderEdgePixels;
#else
                        ++profile.render_edge_pixels;
#endif
#endif
                        r = 8;
                        g = 10;
                        b = 15;
                    }
                    else
                    {
                        const auto& grain = grains[static_cast<std::size_t>(grainId)];
                        r = grain.r;
                        g = grain.g;
                        b = grain.b;
                    }
                }

                auto* pixel = output + static_cast<std::size_t>(x) * 4;
                pixel[0] = r;
                pixel[1] = g;
                pixel[2] = b;
                pixel[3] = 255;
            }
        }
#ifdef MICROSTRUCTURECORE_PROFILE
#ifdef MICROSTRUCTURECORE_OPENMP_RENDER
        profile.render_pixels += localRenderPixels;
        profile.render_edge_pixels += localRenderEdgePixels;
#endif
        profile.render_nanoseconds += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - renderStart).count());
#endif
    }

    void render_reference(std::uint8_t* dst, int stride) const
    {
        if (!dst || stride < w * 4)
            return;

#ifdef MICROSTRUCTURECORE_PROFILE
        const auto renderStart = std::chrono::steady_clock::now();
#endif
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
#ifdef MICROSTRUCTURECORE_PROFILE
                ++profile.render_pixels;
#endif
                const std::size_t pixel = static_cast<std::size_t>(y) * w + x;
                const int grainId = owner[pixel];
                auto* q = dst + static_cast<std::size_t>(y) * stride + x * 4;

                std::uint8_t r = 17;
                std::uint8_t g = 21;
                std::uint8_t b = 29;

                if (grainId >= 0)
                {
                    const bool edge = (x > 0 && owner[pixel - 1] != grainId) ||
                                      (x + 1 < w && owner[pixel + 1] != grainId) ||
                                      (y > 0 && owner[pixel - w] != grainId) ||
                                      (y + 1 < h && owner[pixel + w] != grainId);

                    if (edge)
                    {
#ifdef MICROSTRUCTURECORE_PROFILE
                        ++profile.render_edge_pixels;
#endif
                        r = 8;
                        g = 10;
                        b = 15;
                    }
                    else
                    {
                        const auto& grain = grains[grainId];
                        r = grain.r;
                        g = grain.g;
                        b = grain.b;
                    }
                }

                q[0] = r;
                q[1] = g;
                q[2] = b;
                q[3] = 255;
            }
        }
#ifdef MICROSTRUCTURECORE_PROFILE
        profile.render_nanoseconds += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - renderStart).count());
#endif
    }

    void render(std::uint8_t* dst, int stride) const
    {
        render_optimized(dst, stride);
    }
};

} // namespace

// -----------------------------------------------------------------------------
// C API
// -----------------------------------------------------------------------------

MS_Simulation MS_CALL ms_create(int w, int h, std::uint32_t seed)
{
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192)
        return nullptr;

    try
    {
        return new Sim(w, h, seed);
    }
    catch (...)
    {
        return nullptr;
    }
}

void MS_CALL ms_destroy(MS_Simulation p)
{
    delete static_cast<Sim*>(p);
}

void MS_CALL ms_reset(MS_Simulation p, uint32_t seed)
{
    if (!p)
        return;

    try
    {
        static_cast<Sim*>(p)->reset(seed);
    }
    catch (...)
    {
        // Never allow a C++ exception to cross the C ABI boundary.
    }
}

void MS_CALL ms_set_parameters(MS_Simulation p, double rate, double minVelocity, double maxVelocity)
{
    if (!p)
        return;

    try
    {
        auto& sim = *static_cast<Sim*>(p);

        if (std::isfinite(rate))
            sim.rate = std::clamp(rate, 0.0, 0.001);

        if (std::isfinite(minVelocity))
            sim.vmin = std::clamp(minVelocity, 0.1, 10000.0);

        if (std::isfinite(maxVelocity))
            sim.vmax = std::clamp(maxVelocity, sim.vmin, 10000.0);
    }
    catch (...)
    {
        // Keep the legacy void API failure-neutral and contain C++ exceptions.
    }
}

void MS_CALL ms_step(MS_Simulation p, double dt)
{
    if (!p)
        return;

    try
    {
        static_cast<Sim*>(p)->step(dt);
    }
    catch (...)
    {
        // The C ABI is intentionally void-returning; preserve process safety
        // rather than allowing allocation/runtime exceptions into the host.
    }
}

void MS_CALL ms_render_rgba(MS_Simulation p, std::uint8_t* dst, int stride)
{
    if (!p)
        return;

    try
    {
        static_cast<Sim*>(p)->render(dst, stride);
    }
    catch (...)
    {
        // Preserve the legacy no-op failure behaviour at the C ABI boundary.
    }
}

int MS_CALL ms_get_nucleus_count(MS_Simulation p)
{
    if (!p)
        return 0;

    try
    {
        const auto count = static_cast<Sim*>(p)->grains.size();
        if (count > static_cast<std::size_t>(std::numeric_limits<int>::max()))
            return std::numeric_limits<int>::max();
        return static_cast<int>(count);
    }
    catch (...)
    {
        return 0;
    }
}

double MS_CALL ms_get_simulation_time(MS_Simulation p)
{
    if (!p)
        return 0.0;

    try
    {
        return static_cast<Sim*>(p)->t;
    }
    catch (...)
    {
        return 0.0;
    }
}

double MS_CALL ms_get_coverage(MS_Simulation p)
{
    if (!p)
        return 0.0;

    try
    {
        return static_cast<Sim*>(p)->coverage();
    }
    catch (...)
    {
        return 0.0;
    }
}

uint64_t MS_CALL ms_get_grain_area_pixels(MS_Simulation p,
                                         uint64_t* destination,
                                         int capacity)
{
    if (!p)
        return 0;

    try
    {
        const auto& sim = *static_cast<Sim*>(p);
        const std::size_t required = sim.grains.size();
        if (required > static_cast<std::size_t>(std::numeric_limits<uint64_t>::max()))
            return 0;

        const auto requiredCount = static_cast<uint64_t>(required);
        if (!destination || capacity < 0 ||
            static_cast<std::size_t>(capacity) < required)
            return requiredCount;

        // Build a complete result before touching caller memory. This keeps
        // allocation failures and invalid owner IDs from exposing partial data.
        std::vector<uint64_t> areas(required, 0);
        for (const int ownerId : sim.owner)
        {
            if (ownerId == -1)
                continue;
            if (ownerId < 0 || static_cast<std::size_t>(ownerId) >= required)
                return 0;
            ++areas[static_cast<std::size_t>(ownerId)];
        }

        std::copy(areas.begin(), areas.end(), destination);
        return requiredCount;
    }
    catch (...)
    {
        return 0;
    }
}


#ifdef MICROSTRUCTURECORE_TESTING
// Test-only deterministic seams and state snapshots. These symbols are compiled
// only into opt-in native test/benchmark targets, never the shipped shared library.
MS_API int MS_CALL ms_test_add_grain(MS_Simulation p, double x, double y,
                                     double birth, double velocity)
{
    if (!p || !std::isfinite(x) || !std::isfinite(y) ||
        !std::isfinite(birth) || birth < 0.0 ||
        !std::isfinite(velocity) || velocity <= 0.0)
        return -1;

    auto& sim = *static_cast<Sim*>(p);
    if (sim.grains.size() >= static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return -1;

    try
    {
        sim.grains.push_back({x, y, birth, velocity, 220, 220, 220});
        return static_cast<int>(sim.grains.size() - 1);
    }
    catch (...)
    {
        return -1;
    }
}

MS_API int MS_CALL ms_test_get_grain(MS_Simulation p, int grainId,
                                     double* x, double* y,
                                     double* birth, double* velocity)
{
    if (!p || !x || !y || !birth || !velocity)
        return 0;

    const auto& grains = static_cast<Sim*>(p)->grains;
    if (grainId < 0 || static_cast<std::size_t>(grainId) >= grains.size())
        return 0;

    const auto& grain = grains[static_cast<std::size_t>(grainId)];
    *x = grain.x;
    *y = grain.y;
    *birth = grain.birth;
    *velocity = grain.v;
    return 1;
}

MS_API int MS_CALL ms_test_get_owner(MS_Simulation p, int x, int y)
{
    if (!p)
        return -1;
    const auto& sim = *static_cast<Sim*>(p);
    if (x < 0 || y < 0 || x >= sim.w || y >= sim.h)
        return -1;
    return sim.owner[static_cast<std::size_t>(y) * sim.w + x];
}

MS_API double MS_CALL ms_test_get_arrival(MS_Simulation p, int x, int y)
{
    if (!p)
        return std::numeric_limits<double>::infinity();
    const auto& sim = *static_cast<Sim*>(p);
    if (x < 0 || y < 0 || x >= sim.w || y >= sim.h)
        return std::numeric_limits<double>::infinity();
    return sim.arrival[static_cast<std::size_t>(y) * sim.w + x];
}

MS_API int MS_CALL ms_test_copy_state(MS_Simulation p,
                                      int* ownerDestination,
                                      double* arrivalDestination,
                                      std::uint64_t capacity)
{
    if (!p || !ownerDestination || !arrivalDestination)
        return 0;

    const auto& sim = *static_cast<Sim*>(p);
    if (capacity < static_cast<std::uint64_t>(sim.owner.size()) ||
        sim.owner.size() != sim.arrival.size())
        return 0;

    std::copy(sim.owner.begin(), sim.owner.end(), ownerDestination);
    std::copy(sim.arrival.begin(), sim.arrival.end(), arrivalDestination);
    return 1;
}

MS_API int MS_CALL ms_test_get_transformed_pixels(MS_Simulation p)
{
    if (!p)
        return 0;
    const auto count = static_cast<Sim*>(p)->transformedPixels;
    if (count > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return std::numeric_limits<int>::max();
    return static_cast<int>(count);
}
#endif

#ifdef MICROSTRUCTURECORE_PROFILE
MS_API void MS_CALL ms_profile_reset(MS_Simulation p)
{
    if (p)
        static_cast<Sim*>(p)->profile = {};
}

MS_API void MS_CALL ms_profile_get(MS_Simulation p, MS_ProfileMetrics* metrics)
{
    if (!p || !metrics)
        return;
    *metrics = static_cast<Sim*>(p)->profile;
}
#endif

#ifdef MICROSTRUCTURECORE_TESTING
MS_API void MS_CALL ms_test_render_reference(MS_Simulation p, std::uint8_t* dst, int stride)
{
    if (p)
        static_cast<Sim*>(p)->render_reference(dst, stride);
}
#endif
