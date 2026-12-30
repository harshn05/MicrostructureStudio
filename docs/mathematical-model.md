# Mathematical Model

Microstructure Studio implements a two-dimensional stochastic nucleation and isotropic radial-growth model. The continuous model is sampled on a rectangular pixel grid. It is a kinetic, earliest-arrival construction, not a phase-field or curvature-driven grain-boundary migration model.

## 1. Available-area stochastic nucleation

The nucleation rate `J` is defined per currently available pixel area and per unit time:

[
[J] = \\frac{\\text{nuclei}}{\\text{pixel}^2\\,\\text{s}}.
]

Let `A_available(t)` be the number of pixel centres not yet reached by any grain at time `t`. The accepted-event intensity is

[
\\Lambda(t) = J A_{\\mathrm{available}}(t).
]

Over an interval in which availability is approximately constant,

[
N_{\\mathrm{new}} \\sim
\\operatorname{Poisson}\\!\\left(J A_{\\mathrm{available}}(t)\\Delta t\\right).
]

The implementation realizes this state-dependent intensity using Poisson thinning. Candidate events are generated from a homogeneous upper-bound process with intensity `J A_total`. A candidate is accepted only if its associated pixel centre has not already been reached at the candidate's birth time. Candidate positions are sampled uniformly over the domain, so accepted candidate pixel locations follow the available-area rule.

Availability uses the same pixel-centre convention as ownership. Once a pixel centre has been reached, it remains unavailable for subsequent nucleation. When no pixel centres remain available, no further nuclei are accepted, although the simulation clock may continue to advance.

## 2. Isotropic radial growth

Grain `i` is born at position `(x_i,y_i)`, at time `t_i`, with constant positive radial velocity `v_i`. Its idealized radius is

[
R_i(t)=v_i(t-t_i), \\qquad t\\ge t_i.
]

The current model samples `v_i` from the configured velocity interval. It has no orientation dependence or curvature-dependent velocity.

## 3. Arrival time and ownership

The analytical arrival time of grain `i` at point `(x,y)` is

[
\\tau_i(x,y)=t_i+
\\frac{\\sqrt{(x-x_i)^2+(y-y_i)^2}}{v_i}.
]

Pixel `(x,y)` is represented by its centre `(x+1/2,y+1/2)`. The pixel is owned by the grain with the earliest arrival time at that centre:

[
G(x,y,t)=\\underset{i:\\tau_i(x+1/2,y+1/2)\\le t}{\\operatorname{argmin}}
\\;\\tau_i(x+1/2,y+1/2).
]

If no grain has reached the centre, the pixel remains unowned. The implementation updates an existing owner only when a candidate arrival time is strictly smaller than the stored arrival time. Exact ties therefore retain the previously stored owner; event and grain processing order is part of the numerical behaviour.

## 4. Numerical and reproducibility semantics

The engine processes finite time increments and updates pixels in the newly swept radial region. Candidate event generation, finite-precision arithmetic, pixel-centre sampling, boundary inclusion, and strict tie handling are part of the implementation contract.

The seeded event stream is designed to be independent of timestep partitioning within a compatible build/runtime: the same seed, configuration, and final accumulated simulation time produce the same event stream and microstructure. Bitwise identity across different compilers or standard-library implementations is not guaranteed.

Run records retain seed, dimensions, parameters, ordered timestep history, and final metrics. Replay uses the recorded event/time-step information in an isolated native session. The current public replay verification checks recorded metrics; it does not expose full pixel-state verification through the public C ABI.

## 5. Coverage and grain statistics

Historical transformed coverage and current grain ownership are distinct quantities. Historical coverage counts pixel centres reached at least once and is non-decreasing. A later grain may replace an earlier owner without reducing this historical count.

Current per-grain owned area is computed separately from the owner array. Grains with zero currently owned pixels are retained and reported as zero-area/phantom grains; the available-area nucleation rule prevents new accepted events after all pixel centres have been reached but does not retroactively remove previously accepted grains.

## 6. Model limitations

The current implementation does not represent:

- crystallographic orientation or texture evolution;
- anisotropic growth;
- curvature-driven grain-boundary migration;
- phase-field kinetics;
- solute diffusion or composition-dependent growth;
- elastic interactions or stored-energy effects;
- three-dimensional geometry;
- calibrated material-specific kinetic parameters.

These are possible future model families, not capabilities of the current application. Alternative physics must be specified as a separate selectable model and validated independently of performance optimizations.
