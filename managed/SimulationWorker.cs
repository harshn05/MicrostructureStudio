using System.Collections.Concurrent;
using System.Diagnostics;
using System.Runtime.InteropServices;

namespace MicrostructureStudio;

internal readonly record struct SimulationMetrics(double SimulationTime, int NucleusCount, double Coverage);

internal sealed record SimulationWorkerSnapshot(
    long Sequence,
    SimulationWorkerState State,
    SimulationMetrics Metrics,
    IReadOnlyList<double> TimeSteps,
    Exception? Error = null);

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
}

internal interface ILiveSimulationSessionFactory
{
    ILiveSimulationSession Create(int width, int height, uint seed);
}

/// <summary>
/// Owns a live simulation session on one dedicated thread. All session calls,
/// including creation and disposal, are made by that thread.
/// </summary>
internal sealed class SimulationWorker : IDisposable
{
    private const double CompletionCoverage = 1.0;
    private readonly BlockingCollection<ICommand> _commands = new();
    private readonly Thread _thread;
    private readonly TaskCompletionSource _ready = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private readonly TaskCompletionSource _stopped = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private readonly ILiveSimulationSessionFactory _factory;
    private readonly int _width;
    private readonly int _height;
    private readonly uint _seed;
    private readonly List<double> _timeSteps = [];
    private ILiveSimulationSession? _session;
    private volatile SimulationWorkerState _state = SimulationWorkerState.Paused;
    private long _sequence;
    private bool _disposed;

    internal event Action<SimulationWorkerSnapshot>? SnapshotPublished;

    internal SimulationWorker(
        ILiveSimulationSessionFactory factory,
        int width,
        int height,
        uint seed,
        double nucleationRate,
        double minimumVelocity,
        double maximumVelocity)
    {
        _factory = factory ?? throw new ArgumentNullException(nameof(factory));
        if (width <= 0 || height <= 0)
            throw new ArgumentOutOfRangeException(nameof(width));

        _width = width;
        _height = height;
        _seed = seed;
        _thread = new Thread(() => Run(nucleationRate, minimumVelocity, maximumVelocity))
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

    internal Task ResetAsync(uint seed) => Enqueue(worker =>
    {
        worker._session!.Reset(seed);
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
        Enqueue(worker => worker.CreateSnapshot(includeGrainAreas: includeGrainAreas));

    private Task Enqueue(Action<SimulationWorker> action)
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        var command = new Command(action);
        _commands.Add(command);
        return command.Completion;
    }

    private Task<T> Enqueue<T>(Func<SimulationWorker, T> action)
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        var command = new Command<T>(action);
        _commands.Add(command);
        return command.Completion;
    }

    private void Run(double rate, double minimumVelocity, double maximumVelocity)
    {
        try
        {
            _session = _factory.Create(_width, _height, _seed);
            _session.SetParameters(rate, minimumVelocity, maximumVelocity);
            _ready.TrySetResult();

            long lastTick = Stopwatch.GetTimestamp();
            while (_state is not SimulationWorkerState.Stopping)
            {
                if (_commands.TryTake(out ICommand? command, _state == SimulationWorkerState.Running ? 33 : Timeout.Infinite))
                {
                    command.Execute(this);
                    lastTick = Stopwatch.GetTimestamp();
                }

                if (_state != SimulationWorkerState.Running)
                    continue;

                long now = Stopwatch.GetTimestamp();
                double dt = Math.Clamp(Stopwatch.GetElapsedTime(lastTick, now).TotalSeconds, 0.001, 0.1);
                lastTick = now;
                _session.Step(dt);
                _timeSteps.Add(dt);

                SimulationMetrics metrics = _session.GetMetrics();
                if (metrics.Coverage >= CompletionCoverage)
                    _state = SimulationWorkerState.Completed;

                PublishSnapshot(metrics);
            }

            _state = SimulationWorkerState.Stopped;
        }
        catch (Exception ex)
        {
            _state = SimulationWorkerState.Faulted;
            if (!_ready.Task.IsCompleted)
                _ready.TrySetException(ex);
            PublishSnapshot(error: ex);
            while (_commands.TryTake(out ICommand? pending))
                pending.Fail(ex);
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

    private void PublishSnapshot(SimulationMetrics? metrics = null, Exception? error = null)
    {
        SimulationWorkerSnapshot snapshot = CreateSnapshot(metrics, error);
        SnapshotPublished?.Invoke(snapshot);
    }

    private SimulationWorkerSnapshot CreateSnapshot(SimulationMetrics? metrics = null, Exception? error = null, bool includeGrainAreas = false)
    {
        metrics ??= _session?.GetMetrics() ?? default;
        return new SimulationWorkerSnapshot(
            Interlocked.Increment(ref _sequence),
            _state,
            metrics.Value,
            Array.AsReadOnly(_timeSteps.ToArray()),
            error);
    }

    public void Dispose()
    {
        if (_disposed)
            return;

        _disposed = true;
        if (_state == SimulationWorkerState.Faulted || _state == SimulationWorkerState.Stopped)
        {
            _stopped.Task.GetAwaiter().GetResult();
        }
        else if (!_stopped.Task.IsCompleted)
        {
            var command = new Command(worker => worker._state = SimulationWorkerState.Stopping);
            _commands.Add(command);
            command.Completion.GetAwaiter().GetResult();
            _stopped.Task.GetAwaiter().GetResult();
        }

        _commands.CompleteAdding();
        _commands.Dispose();
    }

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

    public void Dispose() => _handle.Dispose();
}
