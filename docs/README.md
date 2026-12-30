# Documentation

## Start here

- [Project overview, build, and run instructions](../README.md)
- [Current software architecture](architecture.md)
- [Mathematical model](mathematical-model.md)
- [Scientific model contract](scientific-model-contract.md)
- [Release history](../CHANGELOG.md)
- [Project roadmap and remaining work](../roadmap.md)
- [Third-party software notices and release checklist](../THIRD-PARTY-NOTICES.md)

## Engineering history

The phase documents preserve design decisions, test protocols, and measured results from individual implementation stages. They are historical engineering records, not a single consolidated statement of the current implementation.

- Phase 0: test architecture, reference tests, performance baseline, profiling, rendering optimization, and C ABI hardening.
- Phase 1: managed interop, reproducible run records, event-based reproducibility, C ABI design, and replay compatibility.
- Phase 2A: grain statistics, derived metrics, histograms, and scientific export.
- Phase 2B: background worker, UI responsiveness, and workload measurement.
- Phase 2C: production growth profiling, isolated kernel benchmarks, and tile-pruning experiment.
- Phase 2D: deterministic row-parallel growth prototype, benchmark design, and benchmark results.

Use [the roadmap](../roadmap.md) for current status. Historical reports retain the findings and limitations that applied to their recorded experiments.
