# Changelog

## v0.1.0-pre-alpha.1

This is an early public pre-alpha snapshot of Microstructure Studio.

### Included

- Interactive 2D continuous stochastic nucleation and isotropic grain-growth simulation.
- Native C++17 simulation engine exposed through a C ABI and integrated with the Avalonia/.NET desktop UI.
- Background simulation worker, bounded frame delivery and serialized native-session lifecycle operations.
- Grain statistics, histograms, run-record replay and scientific CSV/JSON export.
- Windows x64 self-contained, single-file managed application publishing.
- Release package excludes PDB debugging-symbol files.

### Known limitations

- Windows x64 is the currently supported and published application target.
- The shipped native simulation and rendering code are serial. An opt-in experimental OpenMP path exists for Phase 2D correctness and performance evaluation, but it is not enabled in the production library or used by the application.
- The model uses isotropic constant-velocity radial growth and earliest-arrival pixel ownership. It is not a phase-field, curvature-driven or crystallographic anisotropic model.
- Numerical and performance behaviour should be treated as experimental. This pre-alpha is not intended for production or safety-critical use.
- The release is an early development snapshot and may contain defects, incomplete workflows or breaking changes.

### Build and runtime

The Windows x64 package contains `MicrostructureStudio.exe` and `MicrostructureCore.dll`. The native DLL must remain beside the executable. See the README for build requirements and instructions.

## Unreleased

- Future changes will be recorded here.
