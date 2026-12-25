# Phase 2B-2 — Background simulation and UI responsiveness

**Status:** Design baseline for implementation  
**Branch:** `phase-2b-2/background-simulation-design`  
**Baseline:** `main` at the time this design branch was created  
**Scope:** Move simulation stepping and native state access off the Avalonia UI thread while preserving deterministic simulation behaviour and safe native-handle lifetime.

## 1. Context and observed current behaviour

The current `MainWindow` owns a `SimulationSafeHandle`, drives it from a 33 ms `DispatcherTimer`, and performs the following work synchronously in each timer tick:

1. Reads native coverage.
2. Computes a bounded elapsed-time step.
3. Calls native `Step`.
4. Appends the timestep to the run record.
5. Renders the native framebuffer into an Avalonia `WriteableBitmap`.
6. Reads simulation time, nucleus count and coverage for the status line.

The same UI object also calls native reset, parameter, render, metrics and grain-area APIs. Moving only `Step` to `Task.Run` would therefore be unsafe: the UI could still access or dispose the same handle while the worker is stepping it.

## 2. Core ownership invariant

**One simulation session has exactly one native-handle owner: its dedicated simulation worker.**

After a session starts, every native call for its handle must execute on that worker, including:

- `Step`
- `Reset`
- `SetParameters`
- `RenderRgba`
- metrics and grain-area reads
- native handle destruction

The UI layer must never call `NativeMethods` for the active session. The worker creates and disposes its own `SimulationSafeHandle`. No native handle is shared between active workers.

This is an ownership rule, not merely a lock convention. It prevents accidental concurrent native access and makes disposal ordering explicit.

The isolated replay service remains separate. Its temporary handle is owned by the replay operation on its executing thread and must not be shared with the live UI session.

## 3. Proposed component boundary

Introduce a managed `SimulationWorker` (name may be adjusted during implementation) that owns:

- the active `SimulationSafeHandle`;
- the simulation command loop;
- the run configuration and ordered timestep history;
- cancellation and worker completion;
- creation of immutable state/frame snapshots.

The Avalonia `MainWindow` owns only:

- the worker/session reference;
- the `WriteableBitmap` and all Avalonia visual objects;
- UI control state and presentation;
- dispatching worker snapshots onto the UI dispatcher.

The worker must not reference Avalonia types or controls. A plain managed frame payload (for example, a byte array with width, height, stride and metrics) crosses the boundary. The UI copies the latest complete payload into its bitmap on the UI thread.

## 4. Command and state model

Commands are serialized and processed only by the worker:

- `Start` / `Resume`
- `Pause`
- `Reset(seed)`
- `SetParameters(rate, minVelocity, maxVelocity)`
- `Stop` / disposal

Commands that change simulation state must have an acknowledgement/completion result. A UI operation must not assume that pause, reset or parameter changes have completed merely because a request was queued.

Worker states:

- `Created`: not yet accepting work.
- `Paused`: handle exists; no simulation steps are being advanced.
- `Running`: worker advances the model and publishes snapshots.
- `Stopping`: no new commands accepted except those required to complete shutdown.
- `Stopped`: worker loop has exited and its native handle has been disposed.
- `Faulted`: worker has stopped after an exception; the error is observable by the UI.

Allowed high-level transitions:

```text
Created -> Paused
Paused <-> Running
Created / Paused / Running -> Stopping -> Stopped
Running / Paused -> Faulted
```

Completion at 100% coverage transitions the worker to `Paused` (or a distinct `Completed` state if that materially simplifies UI semantics). It must not continue accepting simulation steps after completion. The existing available-area nucleation behaviour remains unchanged.

## 5. Worker loop and timing

Use one dedicated background thread or a long-lived single-reader task. Do not create one `Task.Run` per timer tick.

The loop waits while paused and advances only while running. Each step uses the same elapsed-time policy as the current UI timer:

- monotonic timestamps via `Stopwatch`;
- clamp `dt` to the currently established [0.001, 0.1] second range;
- update the last-tick timestamp after pause/resume so paused wall time is not injected into the simulation.

The first implementation should preserve the current time-step policy and native call order. Do not change numerical integration, random event generation or native algorithms in this phase.

A maximum frame publication cadence may be applied independently of simulation stepping. Simulation throughput and UI refresh frequency are separate concerns.

## 6. Frame hand-off and back-pressure

Frame delivery must be bounded. Use a latest-frame-wins hand-off with capacity one (or an equivalent atomic latest-snapshot slot):

- a newly rendered snapshot replaces an older snapshot that the UI has not consumed;
- the worker never waits for the UI to display every intermediate frame;
- no unbounded queue of frame buffers is permitted;
- every published frame is a complete immutable snapshot, never a buffer that the worker continues mutating.

The UI polls/consumes the latest snapshot on its dispatcher at a bounded display cadence (initial target: approximately 30 Hz). It copies pixels and updates status text on the UI thread.

For the initial implementation, a full RGBA snapshot is acceptable. Buffer pooling or double-buffer optimizations should be considered only after correctness and memory use are measured. Snapshot dimensions and byte length must be validated before copying.

## 7. Lifecycle semantics

### Pause

Queue a pause command and await its acknowledgement. Once acknowledged, no further `Step` calls may occur until resume. A frame already published may still be displayed.

### Resume

Queue resume and await acknowledgement. Reset the worker's monotonic timing origin so the paused interval is excluded from simulation time.

### Reset

Reset is a barrier command. It is processed after any in-progress native call and before later commands. It resets the same worker-owned handle, reapplies the selected parameters, clears the timestep history, starts a new run record and publishes a fresh initial frame. No stale pre-reset frame may be applied after the reset acknowledgement.

### Parameter change

Treat parameter application as a pause/barrier operation: finish the current native call, apply the parameter update on the worker, reset the timestep origin, and begin a new run record consistent with existing UI semantics. Do not mutate configuration concurrently with a step.

### Resize

Resize replaces the session because dimensions are fixed at native creation. Stop and await the old worker; only after it has exited and disposed its handle may a new worker create the new simulation. Create a matching UI bitmap and reject stale frames carrying the previous session identifier.

### Shutdown / window close

Stop accepting ordinary commands, request cancellation, let any in-progress native call return, dispose the handle on its owner worker, and await worker completion before closing resources. The UI must not dispose the worker-owned handle directly. Avoid blocking the UI thread indefinitely; window-close handling may need an asynchronous closing gate.

### Failure

Any worker exception must stop further native calls, dispose the handle on the owner worker, transition to `Faulted`, and publish an error result. The UI displays a useful failure status and disables actions that require a functioning session. Exceptions must not be silently swallowed.

## 8. Snapshot and run-record consistency

A worker snapshot should carry at least:

- session/generation identifier;
- monotonically increasing snapshot sequence;
- width and height;
- RGBA pixel bytes and row stride (or a documented tightly packed layout);
- simulation time;
- nucleus count;
- coverage;
- worker state;
- optional worker error.

Run-record data (configuration and ordered timesteps) must be captured by the worker. Export requests should obtain an immutable snapshot from the worker through a command, rather than reading the live native handle or mutable timestep list on the UI thread.

Scientific grain-statistics export follows the same rule: request a consistent worker-owned native snapshot (metrics plus ordered grain areas) and then perform pure managed calculations/serialization outside the worker. The worker must not hold its command loop while an asynchronous file picker or disk write is in progress.

## 9. Concurrency and ordering rules

1. Exactly one worker may own a live session handle.
2. No native call may run concurrently with another native call on that handle.
3. No UI code may invoke native methods on the live session.
4. Reset, parameter changes and stop are command barriers.
5. Resize and shutdown await worker exit before replacing/discarding session resources.
6. Every frame carries a session identifier; stale-session frames are ignored.
7. Frame publication is bounded to one pending latest snapshot.
8. Frame data is immutable after publication.
9. Export data is captured atomically by the worker and then treated as immutable.
10. No cancellation token can safely interrupt an in-progress native call. Cancellation is observed between native calls; shutdown waits for the current call to return.

## 10. Instrumentation

Keep these measurements separate:

- native step duration;
- native render/snapshot-copy duration;
- worker loop iteration duration;
- frame publication count;
- frames replaced/dropped by latest-frame-wins;
- UI frame-consumption duration;
- UI dispatcher delay/heartbeat latency;
- end-to-end displayed-frame age;
- simulation steps per second.

Record workload dimensions, seed, compiler/build mode and machine details when reporting performance. Do not describe dropped intermediate display frames as dropped simulation steps.

## 11. Implementation sequence

Deliver this phase in independently reviewable increments:

### P1 — Worker ownership foundation

- Add worker/session abstractions and immutable state/frame contracts.
- Move handle creation, all active-session native calls and disposal into the worker.
- Add serialized command processing and deterministic worker shutdown.
- Keep UI presentation behaviour as close as possible to current behaviour.

### P2 — Bounded frame publication

- Add latest-frame-wins capacity-one publication.
- Consume snapshots on the UI dispatcher.
- Validate dimensions, stride and byte length.
- Ignore stale session generations.

### P3 — Lifecycle commands

- Implement and test pause/resume, reset and parameter barriers.
- Implement stop/resize replacement and asynchronous window shutdown.
- Ensure run-record timestep history remains ordered and correct.

### P4 — Exports and fault handling

- Move run-record and scientific native snapshot capture to worker commands.
- Preserve replay and scientific export semantics.
- Add worker fault propagation and UI recovery behaviour.

### P5 — Responsiveness and throughput evidence

- Add automated lifecycle stress tests.
- Measure UI heartbeat responsiveness during large workloads.
- Report simulation throughput independently of display refresh rate.
- Run the existing native and managed suites and the Release application build.

## 12. Test strategy and acceptance criteria

Managed tests should use an injectable simulation-session abstraction, not require the native DLL for every lifecycle test. A fake session should record thread identity and call ordering.

Required tests:

- all native-session methods are invoked on one owner thread;
- no overlapping calls occur;
- pause acknowledgement prevents later steps until resume;
- paused wall-clock time does not advance simulation time;
- reset occurs after an in-progress step and before later steps;
- parameter changes are serialized with stepping;
- resize waits for old-session disposal before new-session creation;
- stop during an in-progress call waits for safe disposal;
- repeated start/pause/resume/reset/stop cycles do not leak or double-dispose;
- worker exceptions are surfaced and the session is disposed;
- latest-frame publication remains bounded and delivers the newest frame;
- stale frames from an old generation are ignored;
- exported timestep history is ordered and matches the worker's accepted steps;
- 100% completion prevents additional stepping;
- UI heartbeat remains responsive during a large simulation.

Native regression criteria remain unchanged: existing owner/arrival correctness, timestep-partition reproducibility and statistical nucleation tests must continue passing.

## 13. Explicit non-goals

Do not include in Phase 2B-2:

- OpenMP or parallel native ownership updates;
- spatial/tile acceleration;
- changes to nucleation, growth, impingement or pixel ownership physics;
- cross-compiler bitwise reproducibility;
- a general-purpose job scheduler;
- speculative buffer pooling before profiling.

## 14. Initial implementation defaults

| Concern | Initial choice |
|---|---|
| Native handle owner | One dedicated worker per live session |
| Native call serialization | Single-reader command loop |
| Frame hand-off | Capacity-one latest-frame-wins |
| UI refresh | Approximately 30 Hz |
| Simulation dt | Preserve current monotonic 1–100 ms clamp |
| Reset/parameter update | Acknowledged barriers |
| Resize | Stop/join old session, then create new |
| Shutdown | Cancellation between calls, owner-thread disposal, await completion |
| Export capture | Immutable worker-produced snapshots |

These are implementation defaults, not claims that the feature is already present. Adjustments require evidence and must preserve the ownership and lifecycle invariants above.

## 15. Implementation tracking

### P1 — Worker ownership foundation

Merged into `main` through PR #18. The live simulation handle is owned by the dedicated worker, and MainWindow uses worker snapshots for presentation and export capture.

### P2 — Bounded frame publication

Merged into `main` through PR #19:

- A thread-safe capacity-one mailbox replaces an unconsumed snapshot with the newest snapshot.
- Every snapshot carries its session generation, dimensions, and RGBA stride.
- The UI rejects snapshots from retired generations.
- Frame validation checks generation, dimensions, stride, and exact buffer length before copying.
- Automated tests cover latest-frame replacement, mailbox reset, stale-generation rejection, and invalid frame layouts.

### P3 — Worker lifecycle

Implementation is in progress on `phase-2b-2/p3-worker-lifecycle`:

- Add an awaitable worker stop operation while preserving synchronous disposal for non-UI callers.
- Close command admission atomically when stopping or faulted, so commands cannot be queued without a consumer.
- Await owner-thread native disposal before closing the window or replacing a resized session.
- Preserve the pre-resize run state: resume a previously running simulation on the new resolution; keep paused/completed/faulted sessions paused.
- Test command barriers against an in-progress native step.
- Test stop during an in-progress step and repeated lifecycle/disposal cycles.

P3 remains unverified until managed tests, Release application build, and manual resize/shutdown checks pass on the development machine.
