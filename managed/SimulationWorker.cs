using System.Collections.Concurrent;
using System.Diagnostics;
using System.Runtime.InteropServices;

namespace MicrostructureStudio;

internal readonly record struct SimulationMetrics(double SimulationTime, int NucleusCount, double Coverage);

internal sealed record SimulationWorkerDiagnostics(
    long StepCount,
    double StepTotalMilliseconds,
    double StepMaximumMilliseconds,
    long MetricsReadCount,
    double MetricsReadTotalMilliseconds,
    long RenderCount,
    double RenderTotalMilliseconds,
    double RenderMaximumMilliseconds,
    long WorkerIterationCount,
    double WorkerIterationTotalMilliseconds,
    double WorkerIterationMaximumMilliseconds,
    long SnapshotPublicationCount);

internal sealed record SimulationWorkerSnapshot(
    long Generation,
    int Width,
    int Height,
    int Stride,
    long Sequence,
    RunConfiguration Configuration,
    SimulationWorkerState State,
    SimulationMetrics Metrics,
    IReadOnlyList<double> TimeSteps,
    byte[] RgbaFrame,
    ulong[]? GrainAreas = null,
    Exception? Error = null,
    SimulationWorkerDiagnostics? Diagnostics = null,
    long PublishedTimestamp = 0);

internal enum SimulationWorkerState
{
    Paused,
    Running,
    Stopping,
    Stopped,
    Faulted,
    Completed
}

internal interface ILiveSimulationSession : IDisposable
{
    void SetParameters(double nucleationRate, double minimumVelocity, double maximumVelocity);
    void Reset(uint seed);
    void Step(double deltaTime);
    SimulationMetrics GetMetrics();
    byte[] RenderRgba();
    ulong[] GetGrainAreas();
}

internal interface ILiveSimulationSessionFactory
{
    ILiveSimulationSession Create(int width, int height, uint seed);
}

/// <summary>
/// Owns a live simulation session on one dedicated thread. All session calls,
/// including creation, rendering, statistics reads and disposal, are made by that thread.
/// </summary>
internal sealed class SimulationWorker : IDisposable
{
    private const double CompletionCoverage = 1.0;
    private readonly BlockingCollection<ICommand> _commands = new();
    private readonly object _commandGate = new();
    private readonly object _stopGate = new();
    private Task? _stopTask;
    private readonly Thread _thread;
    private readonly TaskCompletionSource _ready = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private readonly TaskCompletionSource _stopped = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private readonly ILiveSimulationSessionFactory _factory;
    private readonly int _width;
    private readonly int _height;
    private readonly long _generation;
    private RunConfiguration _configuration;
    private readonly List<double> _timeSteps = [];
    private ILiveSimulationSession? _session;
    private volatile SimulationWorkerState _state = SimulationWorkerState.Paused;
    private long _sequence;
    private long _stepCount;
    private long _stepTicksTotal;
    private long _stepTicksMaximum;
    private long _metricsReadCount;
    private long _metricsReadTicksTotal;
    private long _metricsReadTicksMaximum;
    private long _renderCount;
    private long _renderTicksTotal;
    private long _renderTicksMaximum;
    private long _workerIterationCount;
    private long _workerIterationTicksTotal;
    private long _workerIterationTicksMaximum;
    private long _snapshotPublicationCount;
    private int _disposed;

    internal event Action<SimulationWorkerSnapshot>? SnapshotPublished;

    internal SimulationWorker(
        ILiveSimulationSessionFactory factory,
        int width,
        int height,
        uint seed,
        double nucleationRate,
        double minimumVelocity,
        double maximumVelocity,
        long generation)
    {
        _factory = factory ?? throw new ArgumentNullException(nameof(factory));
        if (width <= 0 || height <= 0)
            throw new ArgumentOutOfRangeException(nameof(width));

        _width = width;
        _height = height;
        _generation = generation;
        _configuration = new RunConfiguration(1, seed, width, height, nucleationRate, minimumVelocity, maximumVelocity, DateTimeOffset.UtcNow);
        _thread = new Thread(() => Run(seed, nucleationRate, minimumVelocity, maximumVelocity))
        {
            IsBackground = true,
            Name = "Microstructure simulation worker"
        };
        _thread.Start();
        _ready.Task.GetAwaiter().GetResult();
    }

    internal SimulationWorkerState State => _state;
    internal Task Completion => _stopped.Task;

    internal Task StartAsync() => Enqueue(worker =>
    {
        if (worker._state == SimulationWorkerState.Completed)
            throw new InvalidOperationException("The simulation is complete. Reset before starting again.");
        worker._state = SimulationWorkerState.Running;
        worker.PublishSnapshot();
    });

    internal Task PauseAsync() => Enqueue(worker =>
    {
        if (worker._state == SimulationWorkerState.Running)
            worker._state = SimulationWorkerState.Paused;
        worker.PublishSnapshot();
    });

    internal Task ResetAsync(uint seed) => ResetAsync(seed, _configuration with { Seed = seed, CreatedUtc = DateTimeOffset.UtcNow });

    internal Task ResetAsync(uint seed, RunConfiguration configuration) => Enqueue(worker =>
    {
        ArgumentNullException.ThrowIfNull(configuration);
        worker._session!.Reset(seed);
        worker._configuration = configuration;
        worker._timeSteps.Clear();
        worker._state = SimulationWorkerState.Paused;
        worker.PublishSnapshot();
    });

    internal Task ConfigureAndResetAsync(uint seed, double rate, double minimumVelocity, double maximumVelocity, RunConfiguration configuration) => Enqueue(worker =>
    {
        ArgumentNullException.ThrowIfNull(configuration);
        worker._session!.SetParameters(rate, minimumVelocity, maximumVelocity);
        worker._session.Reset(seed);
        worker._configuration = configuration;
        worker._timeSteps.Clear();
        worker._state = SimulationWorkerState.Paused;
        worker.PublishSnapshot();
    });

    internal Task SetParametersAsync(double rate, double minimumVelocity, double maximumVelocity) =>
        Enqueue(worker =>
        {
            worker._session!.SetParameters(rate, minimumVelocity, maximumVelocity);
            worker._state = SimulationWorkerState.Paused;
            worker.PublishSnapshot();
        });

    internal Task<SimulationWorkerSnapshot> CaptureSnapshotAsync(bool includeGrainAreas = false) =>
        Enqueue(worker => worker.CreateSnapshot(includeGrainAreas));

    private Task Enqueue(Action<SimulationWorker> action)
    {
        var command = new Command(action);
        lock (_commandGate)
        {
            ObjectDisposedException.ThrowIf(Volatile.Read(ref _disposed) != 0, this);
            if (_state is SimulationWorkerState.Faulted or SimulationWorkerState.Stopped or SimulationWorkerState.Stopping)
                throw new InvalidOperationException($"The simulation worker is {_state} and cannot accept commands.");
            _commands.Add(command);
        }
        return command.Completion;
    }

    private Task<T> Enqueue<T>(Func<SimulationWorker, T> action)
    {
        var command = new Command<T>(action);
        lock (_commandGate)
        {
            ObjectDisposedException.ThrowIf(Volatile.Read(ref _disposed) != 0, this);
            if (_state is SimulationWorkerState.Faulted or SimulationWorkerState.Stopped or SimulationWorkerState.Stopping)
                throw new InvalidOperationException($"The simulation worker is {_state} and cannot accept commands.");
            _commands.Add(command);
        }
        return command.Completion;
    }

    private void Run(uint seed, double rate, double minimumVelocity, double maximumVelocity)
    {
        try
        {
            _session = _factory.Create(_width, _height, seed);
            _session.SetParameters(rate, minimumVelocity, maximumVelocity);
            _ready.TrySetResult();
            PublishSnapshot();

            long lastTick = Stopwatch.GetTimestamp();
            while (_state is not SimulationWorkerState.Stopping)
            {
                if (_commands.TryTake(out ICommand? command,
                        _state == SimulationWorkerState.Running ? 33 : Timeout.Infinite))
                {
                    command.Execute(this);
                    lastTick = Stopwatch.GetTimestamp();
                }

                if (_state != SimulationWorkerState.Running)
                    continue;

                long iterationStarted = Stopwatch.GetTimestamp();
                long now = Stopwatch.GetTimestamp();
                double dt = Math.Clamp(Stopwatch.GetElapsedTime(lastTick, now).TotalSeconds, 0.001, 0.1);
                lastTick = now;

                long stepStarted = Stopwatch.GetTimestamp();
                _session.Step(dt);
                RecordDuration(ref _stepCount, ref _stepTicksTotal, ref _stepTicksMaximum, stepStarted);
                _timeSteps.Add(dt);

                long metricsStarted = Stopwatch.GetTimestamp();
                SimulationMetrics metrics = _session.GetMetrics();
                RecordDuration(ref _metricsReadCount, ref _metricsReadTicksTotal, ref _metricsReadTicksMaximum, metricsStarted);

                if (metrics.Coverage >= CompletionCoverage)
                    _state = SimulationWorkerState.Completed;

                PublishSnapshot(metrics, iterationStarted: iterationStarted);
            }

            _state = SimulationWorkerState.Stopped;
        }
        catch (Exception ex)
        {
            lock (_commandGate)
                _state = SimulationWorkerState.Faulted;
            if (!_ready.Task.IsCompleted)
                _ready.TrySetException(ex);
            PublishSnapshot(error: ex);
            lock (_commandGate)
            {
                while (_commands.TryTake(out ICommand? pending))
                    pending.Fail(ex);
            }
        }
        finally
        {
            try { _session?.Dispose(); }
            catch (Exception ex)
            {
                _state = SimulationWorkerState.Faulted;
                PublishSnapshot(error: ex);
            }

            _session = null;
            _stopped.TrySetResult();
        }
    }

    private void PublishSnapshot(
        SimulationMetrics? metrics = null,
        Exception? error = null,
        long? iterationStarted = null)
    {
        Interlocked.Increment(ref _snapshotPublicationCount);
        SimulationWorkerSnapshot snapshot;
        Exception? snapshotFailure = null;
        try
        {
            snapshot = CreateSnapshot(false, metrics, error);
            if (iterationStarted.HasValue)
                RecordIteration(iterationStarted.Value);
            snapshot = snapshot with
            {
                Diagnostics = CreateDiagnostics(),
                PublishedTimestamp = Stopwatch.GetTimestamp()
            };
        }
        catch (Exception ex)
        {
            snapshotFailure = ex;
            snapshot = new SimulationWorkerSnapshot(
                _generation, _width, _height, checked(_width * 4),
                Interlocked.Increment(ref _sequence), _configuration, _state,
                metrics ?? default, Array.AsReadOnly(_timeSteps.ToArray()),
                [], null, error ?? ex, CreateDiagnostics(), Stopwatch.GetTimestamp());
        }

        Action<SimulationWorkerSnapshot>? handlers = SnapshotPublished;
        if (handlers is not null)
        {
            foreach (Action<SimulationWorkerSnapshot> handler in handlers.GetInvocationList())
            {
                try { handler(snapshot); }
                catch { /* A UI subscriber must not fault the native simulation owner. */ }
            }
        }

        // A failed frame/statistics capture is a worker failure, not a recoverable
        // empty frame. Publish the diagnostic snapshot, then let Run() fault and stop.
        if (snapshotFailure is not null && error is null)
            throw snapshotFailure;
    }

    private SimulationWorkerSnapshot CreateSnapshot(
        bool includeGrainAreas,
        SimulationMetrics? metrics = null,
        Exception? error = null)
    {
        if (!metrics.HasValue && _session is not null)
        {
            long metricsStarted = Stopwatch.GetTimestamp();
            metrics = _session.GetMetrics();
            RecordDuration(ref _metricsReadCount, ref _metricsReadTicksTotal, ref _metricsReadTicksMaximum, metricsStarted);
        }

        byte[] frame = [];
        if (_session is not null)
        {
            long renderStarted = Stopwatch.GetTimestamp();
            frame = _session.RenderRgba();
            RecordDuration(ref _renderCount, ref _renderTicksTotal, ref _renderTicksMaximum, renderStarted);
        }
        ulong[]? areas = includeGrainAreas ? _session?.GetGrainAreas() ?? [] : null;
        return new SimulationWorkerSnapshot(
            _generation,
            _width,
            _height,
            checked(_width * 4),
            Interlocked.Increment(ref _sequence),
            _configuration,
            _state,
            metrics ?? default,
            Array.AsReadOnly(_timeSteps.ToArray()),
            frame,
            areas,
            error,
            CreateDiagnostics(),
            Stopwatch.GetTimestamp());
    }

    private static void RecordDuration(ref long count, ref long totalTicks, ref long maximumTicks, long started)
    {
        long elapsed = Math.Max(0, Stopwatch.GetTimestamp() - started);
        count++;
        totalTicks += elapsed;
        maximumTicks = Math.Max(maximumTicks, elapsed);
    }

    private void RecordIteration(long started)
    {
        long elapsed = Math.Max(0, Stopwatch.GetTimestamp() - started);
        _workerIterationCount++;
        _workerIterationTicksTotal += elapsed;
        _workerIterationTicksMaximum = Math.Max(_workerIterationTicksMaximum, elapsed);
    }

    private SimulationWorkerDiagnostics CreateDiagnostics() => new(
        _stepCount,
        Stopwatch.GetElapsedTime(0, _stepTicksTotal).TotalMilliseconds,
        Stopwatch.GetElapsedTime(0, _stepTicksMaximum).TotalMilliseconds,
        _metricsReadCount,
        Stopwatch.GetElapsedTime(0, _metricsReadTicksTotal).TotalMilliseconds,
        _renderCount,
        Stopwatch.GetElapsedTime(0, _renderTicksTotal).TotalMilliseconds,
        Stopwatch.GetElapsedTime(0, _renderTicksMaximum).TotalMilliseconds,
        _workerIterationCount,
        Stopwatch.GetElapsedTime(0, _workerIterationTicksTotal).TotalMilliseconds,
        Stopwatch.GetElapsedTime(0, _workerIterationTicksMaximum).TotalMilliseconds,
        _snapshotPublicationCount);

    internal Task StopAsync()
    {
        lock (_stopGate)
            return _stopTask ??= StopCoreAsync();
    }

    private async Task StopCoreAsync()
    {
        if (Environment.CurrentManagedThreadId == _thread.ManagedThreadId)
            throw new InvalidOperationException("SimulationWorker cannot be stopped from its owner thread.");

        Interlocked.Exchange(ref _disposed, 1);
        Command? stopCommand = null;
        lock (_commandGate)
        {
            if (!_stopped.Task.IsCompleted && _state is not (SimulationWorkerState.Faulted or SimulationWorkerState.Stopped))
            {
                stopCommand = new Command(worker => worker._state = SimulationWorkerState.Stopping);
                _commands.Add(stopCommand);
            }
        }

        if (stopCommand is not null)
        {
            try { await stopCommand.Completion.ConfigureAwait(false); }
            catch { /* Worker failure still runs owner-thread cleanup; always await termination. */ }
        }

        await _stopped.Task.ConfigureAwait(false);
        _commands.CompleteAdding();
        _commands.Dispose();
    }

    public void Dispose() => StopAsync().GetAwaiter().GetResult();

    private interface ICommand
    {
        void Execute(SimulationWorker worker);
        void Fail(Exception exception);
    }

    private sealed class Command(Action<SimulationWorker> action) : ICommand
    {
        private readonly TaskCompletionSource _completion = new(TaskCreationOptions.RunContinuationsAsynchronously);
        internal Task Completion => _completion.Task;

        public void Execute(SimulationWorker worker)
        {
            try { action(worker); _completion.TrySetResult(); }
            catch (Exception ex) { _completion.TrySetException(ex); throw; }
        }

        public void Fail(Exception exception) => _completion.TrySetException(exception);
    }

    private sealed class Command<T>(Func<SimulationWorker, T> action) : ICommand
    {
        private readonly TaskCompletionSource<T> _completion = new(TaskCreationOptions.RunContinuationsAsynchronously);
        internal Task<T> Completion => _completion.Task;

        public void Execute(SimulationWorker worker)
        {
            try { _completion.TrySetResult(action(worker)); }
            catch (Exception ex) { _completion.TrySetException(ex); throw; }
        }

        public void Fail(Exception exception) => _completion.TrySetException(exception);
    }
}

internal sealed class NativeLiveSimulationSessionFactory : ILiveSimulationSessionFactory
{
    public ILiveSimulationSession Create(int width, int height, uint seed)
    {
        SimulationSafeHandle? handle = NativeMethods.Create(width, height, seed);
        if (handle is null)
            throw new InvalidOperationException("The native engine could not create the simulation.");
        return new NativeLiveSimulationSession(handle, width, height);
    }
}

internal sealed class NativeLiveSimulationSession : ILiveSimulationSession
{
    private readonly SimulationSafeHandle _handle;
    private readonly int _width;
    private readonly int _height;

    internal NativeLiveSimulationSession(SimulationSafeHandle handle, int width, int height)
    {
        _handle = handle ?? throw new ArgumentNullException(nameof(handle));
        _width = width;
        _height = height;
    }

    public void SetParameters(double nucleationRate, double minimumVelocity, double maximumVelocity) =>
        NativeMethods.SetParameters(_handle, nucleationRate, minimumVelocity, maximumVelocity);

    public void Reset(uint seed) => NativeMethods.Reset(_handle, seed);

    public void Step(double deltaTime) => NativeMethods.Step(_handle, deltaTime);

    public SimulationMetrics GetMetrics() => new(
        NativeMethods.GetSimulationTime(_handle),
        NativeMethods.GetNucleusCount(_handle),
        NativeMethods.GetCoverage(_handle));

    public byte[] RenderRgba()
    {
        byte[] pixels = new byte[checked(_width * _height * 4)];
        GCHandle pin = GCHandle.Alloc(pixels, GCHandleType.Pinned);
        try
        {
            NativeMethods.RenderRgba(_handle, pin.AddrOfPinnedObject(), checked(_width * 4));
        }
        finally
        {
            pin.Free();
        }
        return pixels;
    }

    public ulong[] GetGrainAreas() => GrainStatisticsService.ReadPixelAreas(_handle);

    public void Dispose() => _handle.Dispose();
}

internal static class SimulationResizePolicy
{
    internal static bool ShouldResume(SimulationWorkerState previousState) =>
        previousState == SimulationWorkerState.Running;
}
