using MicrostructureStudio;
using System.Collections.Concurrent;

internal static class SimulationWorkerTests
{
    internal static int Run()
    {
        int failures = 0;
        var factory = new FakeFactory();
        using (var worker = new SimulationWorker(factory, 64, 64, 17, 0.001, 1, 2, 1))
        {
            Check("worker creates session on owner thread", factory.SessionCreated.Wait(TimeSpan.FromSeconds(2)) &&
                factory.CreatedThreadId == factory.SessionThreadId, ref failures);

            worker.StartAsync().GetAwaiter().GetResult();
            Thread.Sleep(40);
            worker.PauseAsync().GetAwaiter().GetResult();
            SimulationWorkerSnapshot paused = worker.CaptureSnapshotAsync().GetAwaiter().GetResult();
            int countAtPause = factory.Session!.StepCount;
            Thread.Sleep(30);
            Check("pause acknowledgement prevents further steps",
                worker.State == SimulationWorkerState.Paused && factory.Session.StepCount == countAtPause, ref failures);
            Check("snapshot preserves accepted timestep history",
                paused.TimeSteps.Count == countAtPause, ref failures);
            SimulationWorkerSnapshot rendered = worker.CaptureSnapshotAsync(includeGrainAreas: true).GetAwaiter().GetResult();
            Check("render snapshot has expected RGBA dimensions",
                rendered.RgbaFrame.Length == 64 * 64 * 4, ref failures);
            Check("snapshot carries session generation, frame layout and run identity",
                rendered.Generation == 1 && rendered.Width == 64 && rendered.Height == 64 &&
                rendered.Stride == 64 * 4 && rendered.Configuration.Seed == 17 &&
                rendered.Configuration.Width == 64 && rendered.Configuration.Height == 64 &&
                rendered.Configuration.NucleationRate == 0.001, ref failures);
            Check("render snapshot is captured on owner thread",
                factory.Session.RenderThreadId == factory.SessionThreadId, ref failures);
            Check("grain statistics snapshot is captured on owner thread",
                factory.Session.GrainAreasThreadId == factory.SessionThreadId &&
                rendered.GrainAreas is { Length: 0 }, ref failures);
            Check("worker diagnostics count steps, metrics reads, renders and publications",
                rendered.Diagnostics is { StepCount: > 0, MetricsReadCount: > 0, RenderCount: > 0,
                    WorkerIterationCount: > 0, SnapshotPublicationCount: > 0 }, ref failures);
            Check("worker diagnostics expose monotonic durations and publication timestamp",
                rendered.Diagnostics is { StepTotalMilliseconds: >= 0, RenderTotalMilliseconds: > 0,
                    RenderMaximumMilliseconds: > 0 } && rendered.PublishedTimestamp > 0, ref failures);

            worker.ConfigureAndResetAsync(18, 0.002, 2, 3,
                new RunConfiguration(1, 18, 64, 64, 0.002, 2, 3, DateTimeOffset.UtcNow)).GetAwaiter().GetResult();
            SimulationWorkerSnapshot resetSnapshot = worker.CaptureSnapshotAsync().GetAwaiter().GetResult();
            Check("reset atomically replaces run identity with reset state",
                resetSnapshot.Configuration.Seed == 18 && resetSnapshot.Configuration.NucleationRate == 0.002 &&
                resetSnapshot.Configuration.MinimumVelocity == 2 && resetSnapshot.TimeSteps.Count == 0, ref failures);
            Check("reset is serialized on owner thread",
                factory.Session.LastResetThreadId == factory.SessionThreadId, ref failures);
        }

        Check("session disposed on owner thread",
            factory.Session!.Disposed && factory.Session.DisposeThreadId == factory.SessionThreadId, ref failures);

        var failingFactory = new FakeFactory { ThrowOnStep = true };
        using (var worker = new SimulationWorker(failingFactory, 64, 64, 19, 0.001, 1, 2, 2))
        {
            worker.StartAsync().GetAwaiter().GetResult();
            Check("worker surfaces native-session failure",
                SpinWait.SpinUntil(() => worker.State == SimulationWorkerState.Faulted, TimeSpan.FromSeconds(2)), ref failures);
        }
        Check("faulted session is disposed by owner",
            failingFactory.Session!.Disposed && failingFactory.Session.DisposeThreadId == failingFactory.SessionThreadId, ref failures);

        var renderFailureFactory = new FakeFactory { ThrowOnRender = true };
        using (var worker = new SimulationWorker(renderFailureFactory, 64, 64, 20, 0.001, 1, 2, 4))
        {
            Check("render failure faults and terminates worker",
                SpinWait.SpinUntil(() => worker.State == SimulationWorkerState.Faulted &&
                    worker.Completion.IsCompleted, TimeSpan.FromSeconds(2)), ref failures);
        }
        Check("render-faulted session is disposed by owner",
            renderFailureFactory.Session is { Disposed: true } &&
            renderFailureFactory.Session.DisposeThreadId == renderFailureFactory.SessionThreadId, ref failures);

        var createFailureFactory = new FakeFactory { ThrowOnCreate = true };
        bool createFailed = false;
        try
        {
            _ = new SimulationWorker(createFailureFactory, 64, 64, 21, 0.001, 1, 2, 5);
        }
        catch (InvalidOperationException)
        {
            createFailed = true;
        }
        Check("worker initialization failure is reported to constructor", createFailed, ref failures);

        var disposeFailureFactory = new FakeFactory { ThrowOnDispose = true };
        var disposeFailureWorker = new SimulationWorker(disposeFailureFactory, 64, 64, 22, 0.001, 1, 2, 6);
        disposeFailureWorker.StopAsync().GetAwaiter().GetResult();
        Check("disposal failure leaves worker faulted and terminated",
            disposeFailureWorker.State == SimulationWorkerState.Faulted &&
            disposeFailureWorker.Completion.IsCompleted, ref failures);

        Check("resize resumes only a previously running simulation",
            SimulationResizePolicy.ShouldResume(SimulationWorkerState.Running) &&
            !SimulationResizePolicy.ShouldResume(SimulationWorkerState.Paused) &&
            !SimulationResizePolicy.ShouldResume(SimulationWorkerState.Completed) &&
            !SimulationResizePolicy.ShouldResume(SimulationWorkerState.Faulted), ref failures);

        var blockingFactory = new BlockingFactory();
        var blockingWorker = new SimulationWorker(blockingFactory, 64, 64, 23, 0.001, 1, 2, 3);
        blockingWorker.StartAsync().GetAwaiter().GetResult();
        Check("blocking fake entered native step",
            blockingFactory.Session.StepEntered.Wait(TimeSpan.FromSeconds(2)), ref failures);

        RunConfiguration exportConfiguration = new(1, 24, 64, 64, 0.004, 2, 5, DateTimeOffset.UtcNow);
        Task reset = blockingWorker.ResetAsync(24, exportConfiguration);
        Task parameters = blockingWorker.SetParametersAsync(0.002, 2, 3);
        Task<SimulationWorkerSnapshot> exportCapture = blockingWorker.CaptureSnapshotAsync(includeGrainAreas: true);
        Check("reset, parameters and export capture wait behind in-progress step",
            !reset.IsCompleted && !parameters.IsCompleted && !exportCapture.IsCompleted, ref failures);
        blockingFactory.Session.AllowStep.Set();
        Task.WhenAll(reset, parameters, exportCapture).GetAwaiter().GetResult();
        SimulationWorkerSnapshot capturedAfterReset = exportCapture.GetAwaiter().GetResult();
        Check("reset and parameter barriers execute on owner thread in order",
            blockingFactory.Session.ResetThreadId == blockingFactory.Session.OwnerThreadId &&
            blockingFactory.Session.ParametersThreadId == blockingFactory.Session.OwnerThreadId &&
            blockingFactory.Session.ResetCount == 1 && blockingFactory.Session.ParameterCount == 2, ref failures);
        Check("queued export captures one consistent post-reset worker snapshot",
            capturedAfterReset.Configuration == exportConfiguration &&
            capturedAfterReset.TimeSteps.Count == 0 &&
            capturedAfterReset.Metrics.NucleusCount == 1 &&
            capturedAfterReset.GrainAreas is { Length: 0 } &&
            capturedAfterReset.RgbaFrame.Length == 64 * 64 * 4, ref failures);

        blockingFactory.Session.BlockNextStep = true;
        blockingWorker.StartAsync().GetAwaiter().GetResult();
        Check("worker re-entered a blocked step before stop",
            blockingFactory.Session.SecondStepEntered.Wait(TimeSpan.FromSeconds(2)), ref failures);
        Task stopping = blockingWorker.StopAsync();
        Thread.Sleep(30);
        Check("stop waits for in-progress native step",
            !stopping.IsCompleted, ref failures);
        blockingFactory.Session.AllowSecondStep.Set();
        stopping.GetAwaiter().GetResult();
        Check("stop disposes session on owner thread",
            blockingFactory.Session.Disposed &&
            blockingFactory.Session.DisposeThreadId == blockingFactory.Session.OwnerThreadId, ref failures);

        // Exercise repeated lifecycle barriers and session replacement. A replacement
        // must never be created until the previous worker has completed owner-thread disposal.
        for (uint i = 0; i < 25; i++)
        {
            var cycleFactory = new FakeFactory();
            var cycleWorker = new SimulationWorker(cycleFactory, 64, 64, i + 30, 0.001, 1, 2, 10 + i);
            bool commandsSucceeded = true;
            try
            {
                for (int round = 0; round < 4; round++)
                {
                    cycleWorker.StartAsync().GetAwaiter().GetResult();
                    cycleWorker.PauseAsync().GetAwaiter().GetResult();
                    cycleWorker.ResetAsync(i + 31 + (uint)round).GetAwaiter().GetResult();
                    cycleWorker.SetParametersAsync(0.003 + round * 0.001, 1, 4).GetAwaiter().GetResult();
                }
            }
            catch
            {
                commandsSucceeded = false;
            }

            cycleWorker.StopAsync().GetAwaiter().GetResult();
            bool disposedExactlyOnce = cycleFactory.Session is { Disposed: true } &&
                cycleFactory.Session.DisposeCount == 1 &&
                cycleFactory.Session.DisposeThreadId == cycleFactory.SessionThreadId &&
                cycleWorker.Completion.IsCompleted;

            // Model resize replacement ordering: the old session is fully stopped and
            // disposed before the next generation's factory is allowed to create a session.
            var replacementFactory = new FakeFactory();
            using var replacementWorker = new SimulationWorker(
                replacementFactory, 96, 80, i + 60, 0.001, 1, 2, 100 + i);
            bool replacementCreatedAfterDisposal = disposedExactlyOnce &&
                replacementFactory.SessionCreated.IsSet &&
                cycleFactory.Session!.Disposed;

            Check($"lifecycle stress cycle {i + 1} completes commands and disposes once",
                commandsSucceeded && disposedExactlyOnce, ref failures);
            Check($"session replacement cycle {i + 1} follows completed disposal",
                replacementCreatedAfterDisposal, ref failures);
        }

        return failures;
    }

    private static void Check(string name, bool passed, ref int failures)
    {
        Console.WriteLine($"{(passed ? "PASS" : "FAIL")}: {name}");
        if (!passed) failures++;
    }

    private sealed class FakeFactory : ILiveSimulationSessionFactory
    {
        internal readonly ManualResetEventSlim SessionCreated = new();
        internal FakeSession? Session { get; private set; }
        internal int CreatedThreadId { get; private set; }
        internal int SessionThreadId => Session?.OwnerThreadId ?? -1;
        internal bool ThrowOnStep { get; init; }
        internal bool ThrowOnRender { get; init; }
        internal bool ThrowOnCreate { get; init; }
        internal bool ThrowOnDispose { get; init; }

        public ILiveSimulationSession Create(int width, int height, uint seed)
        {
            if (ThrowOnCreate) throw new InvalidOperationException("Injected initialization failure.");
            CreatedThreadId = Environment.CurrentManagedThreadId;
            Session = new FakeSession(ThrowOnStep, ThrowOnRender, ThrowOnDispose);
            SessionCreated.Set();
            return Session;
        }
    }

    private sealed class FakeSession(bool throwOnStep, bool throwOnRender, bool throwOnDispose) : ILiveSimulationSession
    {
        internal int OwnerThreadId { get; } = Environment.CurrentManagedThreadId;
        private int _stepCount;
        internal int StepCount => Volatile.Read(ref _stepCount);
        internal int LastResetThreadId { get; private set; }
        internal int RenderThreadId { get; private set; }
        internal int GrainAreasThreadId { get; private set; }
        internal int DisposeThreadId { get; private set; }
        internal int DisposeCount { get; private set; }
        internal int ParametersThreadId { get; private set; }
        internal int ParameterCount { get; private set; }
        internal int ResetCount { get; private set; }
        internal bool Disposed { get; private set; }

        public void SetParameters(double nucleationRate, double minimumVelocity, double maximumVelocity)
        {
            ParametersThreadId = Environment.CurrentManagedThreadId;
            ParameterCount++;
        }
        public void Reset(uint seed)
        {
            LastResetThreadId = Environment.CurrentManagedThreadId;
            ResetCount++;
        }
        public void Step(double deltaTime)
        {
            if (throwOnStep) throw new InvalidOperationException("Injected worker failure.");
            Interlocked.Increment(ref _stepCount);
        }
        public SimulationMetrics GetMetrics() => new(StepCount * 0.001, StepCount, 0);
        public byte[] RenderRgba()
        {
            RenderThreadId = Environment.CurrentManagedThreadId;
            if (throwOnRender) throw new InvalidOperationException("Injected render failure.");
            return new byte[64 * 64 * 4];
        }
        public ulong[] GetGrainAreas()
        {
            GrainAreasThreadId = Environment.CurrentManagedThreadId;
            return [];
        }
        public void Dispose()
        {
            DisposeThreadId = Environment.CurrentManagedThreadId;
            DisposeCount++;
            Disposed = true;
            if (throwOnDispose) throw new InvalidOperationException("Injected disposal failure.");
        }
    }

    private sealed class BlockingFactory : ILiveSimulationSessionFactory
    {
        internal BlockingSession Session { get; private set; } = null!;

        public ILiveSimulationSession Create(int width, int height, uint seed)
        {
            Session = new BlockingSession();
            return Session;
        }
    }

    private sealed class BlockingSession : ILiveSimulationSession
    {
        internal readonly ManualResetEventSlim StepEntered = new();
        internal readonly ManualResetEventSlim AllowStep = new();
        internal readonly ManualResetEventSlim SecondStepEntered = new();
        internal readonly ManualResetEventSlim AllowSecondStep = new();
        internal int OwnerThreadId { get; } = Environment.CurrentManagedThreadId;
        internal int ResetThreadId { get; private set; }
        internal int ParametersThreadId { get; private set; }
        internal int ResetCount { get; private set; }
        internal int ParameterCount { get; private set; }
        internal int DisposeThreadId { get; private set; }
        internal bool BlockNextStep { get; set; }
        internal bool Disposed { get; private set; }
        private int _steps;

        public void SetParameters(double nucleationRate, double minimumVelocity, double maximumVelocity)
        {
            ParametersThreadId = Environment.CurrentManagedThreadId;
            ParameterCount++;
        }

        public void Reset(uint seed)
        {
            ResetThreadId = Environment.CurrentManagedThreadId;
            ResetCount++;
        }

        public void Step(double deltaTime)
        {
            int step = Interlocked.Increment(ref _steps);
            if (step == 1)
            {
                StepEntered.Set();
                AllowStep.Wait(TimeSpan.FromSeconds(5));
            }
            else if (BlockNextStep)
            {
                SecondStepEntered.Set();
                AllowSecondStep.Wait(TimeSpan.FromSeconds(5));
            }
        }

        public SimulationMetrics GetMetrics() => new(_steps * 0.001, _steps, 0);
        public byte[] RenderRgba() => new byte[64 * 64 * 4];
        public ulong[] GetGrainAreas() => [];
        public void Dispose()
        {
            DisposeThreadId = Environment.CurrentManagedThreadId;
            Disposed = true;
        }
    }
}
