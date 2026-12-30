# Scientific Model Contract

**Status:** Current reference-model contract  
**Scope:** Scientific and numerical semantics of the shipped serial 2D simulation. This document describes the implementation contract; it does not claim that planned model extensions are implemented.

## 1. Model identity

Microstructure Studio implements continuous stochastic nucleation, isotropic constant-velocity radial growth, and earliest-arrival grain ownership sampled at pixel centres on a rectangular 2D grid. The current production solver is serial.

The model is kinetic and earliest-arrival based. It is not a phase-field model, a curvature-driven grain-boundary migration model, or a crystallographic texture-evolution model.

## 2. Domain and pixel sampling

The domain has integer width \(w\) and height \(h\). Pixel \((x,y)\), with \(0 \le x < w\) and \(0 \le y < h\), is represented by its centre:

$$
\mathbf{x}_{xy}=\left(x+\frac{1}{2},\ y+\frac{1}{2}\right).
$$

Nucleus positions are sampled continuously over the domain. Distances are Euclidean and expressed in pixel-coordinate units.

## 3. Nucleation

The nucleation rate \(J\) is defined per currently available pixel area and per unit time, with units of nuclei per pixel squared per second. Availability is based on pixel centres not yet reached by any grain.

Candidate nucleus coordinates \((x_c,y_c)\) are continuous and uniformly sampled over the domain. The candidate's containing pixel is determined by \((\lfloor x_c \rfloor,\lfloor y_c \rfloor)\); availability is checked at the centre of that pixel, not at the continuous candidate coordinate.

The accepted-event intensity is

$$
\lambda(t)=J A_{\mathrm{available}}(t).
$$

The implementation uses a homogeneous upper-bound Poisson candidate process and thinning: candidates are accepted only when the containing pixel's centre is still available at the candidate birth time. Once all pixel centres have been reached, no further candidates are accepted.

This is distinct from the earlier homogeneous full-domain candidate-acceptance rule documented in some historical phase notes. Those notes describe their own historical implementation stage and must not override this current contract.

## 4. Growth and ownership

Each grain has a birth position, birth time, and constant positive scalar radial velocity. Velocity \(v_i\) is expressed in pixels per second, and simulation time \(t\) is measured in seconds. Its ideal radius is

$$
R_i(t)=v_i(t-t_i).
$$

Its analytical arrival time at a point is

$$
\tau_i(\mathbf{x})=t_i+\frac{\lVert\mathbf{x}-\mathbf{x}_i\rVert_2}{v_i}.
$$

A pixel centre is assigned to the grain with the earliest arrival time that has reached it. Ownership is updated only for a strictly earlier computed arrival time. Exact computed ties retain the previously stored owner, so iteration/event order is part of the implementation semantics. Arrival times are evaluated using floating-point arithmetic; numerically near-equal values are not treated as ties using an explicit tolerance.

## 5. Time stepping and reproducibility

The engine advances through finite time increments. Candidate event generation and grain growth are processed while preserving the event-time ordering required by the implementation.

The event stream is seeded and designed to be timestep-partition independent within a compatible build/runtime. Identical seed, configuration, and final accumulated simulation time yield the same event stream and microstructure regardless of timestep partitioning. Cross-compiler and cross-standard-library bitwise identity is not guaranteed.

Run records preserve the seed, domain, parameters, ordered timestep sequence, final time, and metrics. Replay uses an isolated temporary native session. Current public replay verification compares reported metrics; complete pixel-owner/arrival arrays are not exposed through the public replay API.

## 6. Coverage and ownership statistics

Historical transformed coverage counts pixel centres reached at least once. It is not the same as current owned-domain fraction. Ownership can change when an earlier-arriving grain replaces a pixel's current owner, while historical transformed coverage does not decrease.

Per-grain area statistics are calculated from current owner assignments. Zero-area grains are retained and counted; they are not silently removed. A candidate can be accepted because its containing pixel centre is available at the candidate birth time, yet the new grain may never own a pixel: another grain can reach that centre before the new grain's arrival, and the new grain may lose ownership of every centre it reaches. The available-area nucleation rule prevents further accepted nucleation after all pixel centres have been reached but does not retroactively delete grains accepted earlier.

## 7. Change-control requirements

1. Treat this model as the reference implementation for correctness and optimization work.
2. Separate changes to physics or stochastic event acceptance from performance-only changes.
3. Preserve pixel-centre sampling, strict tie behaviour, and ownership semantics unless a separately reviewed model change explicitly replaces them.
4. Compare optimizations against a trusted serial reference using complete available state, not screenshots alone.
5. Record workload, compiler, build type, dimensions, parameters, seed/event schedule, timestep sequence, and measured metric for performance claims.
6. Keep experimental parallel implementations out of the production solver unless correctness, race-safety, memory, and performance evidence justify integration.

## 8. Explicit limitations

The current model does not include anisotropic growth, curvature-driven migration, phase-field kinetics, solute diffusion, crystallographic orientation/texture, elastic interactions, 3D geometry, or calibrated material-specific parameters. Any such capability requires its own mathematical contract and validation.
