# Phase 2B-2 P5 — Measurement contract

**Status:** P5.1–P5.3 complete and merged; P5.4 in progress  
**Branch:** `phase-2b-2/p5-reproducible-workload-baseline`  
**Scope:** Add low-overhead, monotonic-clock diagnostics across worker, mailbox, and UI presentation. This work does not change simulation scheduling, numerical behaviour, rendering policy, or frame-buffer allocation.

## 1. Purpose

P5 must establish a reproducible responsiveness and throughput baseline before any optimization. Measurements must distinguish simulation work from presentation work. In particular, a replaced pending UI snapshot is not a dropped simulation step.

This document defines the measurement boundaries and the staged implementation.

## 2. Measurement boundaries

### Worker-side measurements

All durations use `Stopwatch.GetTimestamp()` / `Stopwatch.GetElapsedTime()`, never wall-clock time.

- **Native step duration:** time spent inside one `ILiveSimulationSession.Step(dt)` call.
- **Metrics-read duration:** time spent obtaining simulation time, nucleus count, and coverage when a fresh native metrics read is required.
- **Render duration:** time spent producing one immutable RGBA snapshot.
- **Worker iteration duration:** elapsed worker-side time for one running iteration, including step, metrics, snapshot render, and publication callback dispatch. It is not equivalent to native step time.
- **Counts:** completed simulation steps, metrics reads, rendered snapshots, worker iterations, and published snapshots.

The diagnostic snapshot exposes count, cumulative duration, and maximum duration where applicable. Cumulative values permit a mean to be calculated; later reporting should also calculate percentiles from a bounded sample or a dedicated benchmark harness rather than infer them from maxima.

### Mailbox measurements

The capacity-one mailbox records:

- accepted snapshot publications;
- pending snapshots replaced by a newer snapshot;
- snapshots consumed by the UI;
- stale-generation publications rejected.

The counters describe presentation hand-off only. They must never be labelled as simulation-step drops.

### UI measurements (P5.3)

The UI layer separately measures:

- dispatcher heartbeat scheduling delay against a monotonic expected schedule;
- time spent applying a valid snapshot to the Avalonia bitmap and associated status controls;
- snapshot age at UI application start, calculated from the worker's monotonic publication timestamp;
- number of snapshots successfully consumed and applied by the UI.

Heartbeat callbacks run on the Avalonia UI dispatcher. Expected due times advance from the prior scheduled due time, not from callback completion, so sustained dispatcher lag remains visible rather than being hidden by timer drift. Snapshot application timing excludes mailbox waiting and worker-side work. Snapshot age includes worker publication-to-UI-application delay. Invalid, stale-generation, fault-only, or rejected frames must not be counted as successfully displayed frames. The UI must not call native methods or block the worker to collect these measurements.

## 3. Aggregation and overhead

Counters are accumulated on the worker owner thread or under the mailbox's existing lock. Snapshots copy immutable diagnostic values. No per-step logging, unbounded sample queue, or additional frame copy is introduced.

The first increment retains cumulative and maximum durations. A later controlled benchmark may collect bounded samples for median and percentile reporting. Instrumentation overhead itself must be considered when interpreting results.

## 4. Workload metadata

Every reported run must identify:

- domain width and height;
- seed and simulation parameters;
- compiler and native build configuration;
- managed runtime and application build configuration;
- CPU model and logical processor count;
- workload duration / stopping condition;
- warm-up and measured repetitions.

Compare the same seed/configuration and workload definition across runs. Do not claim a general speedup from one machine or one run.

## 5. Staged delivery

### P5.1 — Lifecycle stress coverage

Complete in PR #22. Repeated worker lifecycle and safe replacement are covered by automated tests.

### P5.2 — Worker and mailbox instrumentation

- Add monotonic worker timing/count diagnostics for step, metrics read, render, worker iteration, and snapshot publication.
- Add mailbox counters for accepted, replaced, consumed, and stale-rejected snapshots.
- Test counter semantics and ensure instrumentation does not alter command ordering or lifecycle behaviour.

### P5.3 — UI responsiveness instrumentation

- Add a dispatcher heartbeat with measured scheduling delay using monotonic expected due times.
- Measure valid UI snapshot application duration and snapshot age at application start.
- Count successfully applied snapshots separately from mailbox consumption/replacement.
- Keep all UI measurements independent of simulation-step throughput.

### P5.4 — Reproducible workload baseline

Defined in [P5.4 workload baseline design](phase-2b-2-p5.4-workload-baseline-design.md). Extend the existing opt-in native benchmark rather than introducing a competing harness. Add a production-worker/Avalonia observation path so worker step throughput, UI presentation rate, mailbox hand-off, heartbeat delay, snapshot age and application duration remain separately reportable. Record raw observations and machine/build metadata; report medians and spread across repeated runs. Only then evaluate whether any optimization is justified.

## 6. Explicit non-goals

This measurement work does not include physics/model changes, native parallelism, spatial acceleration, frame cadence changes, buffer pooling, double buffering, or other performance optimizations.

## 7. Implementation tracking

### P5.2 — Worker and mailbox instrumentation

Implemented on `phase-2b-2/p5-measurement-foundation`:

- Worker snapshots now carry monotonic cumulative and maximum timings for native step, metrics reads, RGBA rendering, and complete worker iterations.
- Worker snapshots carry counts for steps, metrics reads, renders, iterations, and snapshot publications.
- Snapshot timestamps use the same monotonic `Stopwatch` clock so the UI can later calculate displayed-frame age.
- The capacity-one mailbox counts accepted publications, pending replacements, consumed snapshots, and stale-generation rejections.
- Managed tests assert the worker diagnostic fields and exact mailbox counter semantics.

User-confirmed local verification: the complete managed test suite and Release application build pass. Merged in PR #23 (merge commit `7eb0b75d731b8d0c7c566ceb73860ba114e6801a`).


### P5.3 — UI responsiveness instrumentation

Complete and merged in PR #24 (merge commit `248c0db76ee9d3a33fe155582569f38c20b89011`). The user confirmed the full managed test suite and Release application build pass.

### P5.4 — Reproducible workload baseline

Design documented in [P5.4 workload baseline design](phase-2b-2-p5.4-workload-baseline-design.md). Implementation is in progress on `phase-2b-2/p5-reproducible-workload-baseline`.
