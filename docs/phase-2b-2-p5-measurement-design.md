# Phase 2B-2 P5 — Measurement contract

**Status:** P5.2 instrumentation foundation  
**Branch:** `phase-2b-2/p5-measurement-foundation`  
**Scope:** Add low-overhead, monotonic-clock diagnostics to the managed worker and bounded snapshot mailbox. This increment does not change simulation scheduling, numerical behaviour, rendering policy, or frame-buffer allocation.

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

### UI measurements (next increment)

The UI layer will separately measure:

- dispatcher heartbeat delay against a monotonic expected schedule;
- time spent applying a snapshot to the Avalonia bitmap/status UI;
- snapshot age at UI consumption, using the worker publication timestamp;
- UI-consumed snapshot count.

The UI must not call native methods or block the worker to collect these measurements.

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

- Add a dispatcher heartbeat with measured scheduling delay.
- Measure UI snapshot application duration and displayed-frame age.
- Keep all UI measurements independent of simulation-step throughput.

### P5.4 — Reproducible workload baseline

- Run representative domain sizes with fixed seeds and recorded machine/build metadata.
- Report simulation steps per second independently from display refresh and mailbox replacement.
- Record medians and spread across repeated runs.
- Only then evaluate whether any optimization is justified.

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

Local managed-suite and Release-build verification remains required before this increment can be considered complete.
