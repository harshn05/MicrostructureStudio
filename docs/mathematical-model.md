
## Mathematical Model

### 1. Continuous Stochastic Nucleation

The nucleation rate \(J\) is defined per unit of **currently available area** and per unit time:

$
[J] = \frac{\text{nuclei}}{\text{pixel}^2\,\text{s}}
$

For this 2D pixel model, let \(A_{\mathrm{available}}(t)\) be the number of pixel centres not yet reached by any grain at time \(t\). The instantaneous nucleation intensity is:

$
\Lambda(t) = J A_{\mathrm{available}}(t)
$

Over a sufficiently small interval where availability is approximately constant:

$
N_{\mathrm{new}} \sim
\mathrm{Poisson}\!\left(J A_{\mathrm{available}}(t)\Delta t\right)
$

The implementation samples candidate events from a homogeneous upper-bound process with intensity \(J A_{\mathrm{total}}\), then rejects a candidate if its pixel centre has already been reached at the candidate birth time. This thinning procedure gives the required state-dependent accepted intensity \(J A_{\mathrm{available}}(t)\). Candidate positions are uniform over the domain, so accepted positions are uniform over currently available pixels.

Availability uses the same pixel-centre convention as grain ownership. Once a pixel centre has been reached, it is unavailable permanently. When no available pixels remain, the accepted nucleation intensity is zero. The simulation clock may continue advancing in the native engine, but no further nuclei are created.

### 2. Isotropic Radial Growth

A nucleus born at position \((x_i, y_i)\) and time \(t_i\) grows radially at a constant velocity \(v_i\). Its radius at time \(t\) is:

$$
R_i(t) = v_i(t - t_i)
$$

### 3. Grain Arrival Time

The arrival time of grain \(i\) at a point \((x,y)\) is:

$$
\tau_i(x,y) =
t_i +
\frac{
    \sqrt{(x-x_i)^2 + (y-y_i)^2}
}{
    v_i
}
$$

### 4. Grain Ownership and Impingement

Each point in the simulation domain is assigned to the grain with the earliest arrival time:

$$
G(x,y) = \arg\min_i \tau_i(x,y)
$$

This determines grain ownership and naturally accounts for grain impingement.

### Model Characteristics

The resulting model is an **isotropic, constant-velocity, kinetic Voronoi-like growth model** with continuous stochastic nucleation and grain impingement.

It is important to distinguish this approach from:

- Curvature-driven grain-boundary migration.
- Phase-field models.
