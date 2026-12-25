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
            Check("snapshot carries session generation and frame layout",
                rendered.Generation == 1 && rendered.Width == 64 && rendered.Height == 64 &&
                rendered.Stride == 64 * 4, ref failures);
            Check("render snapshot is captured on owner thread",
                factory.Session.RenderThreadId == factory.SessionThreadId, ref failures);
            Check("grain statistics snapshot is captured on owner thread",
                factory.Session.GrainAreasThreadId == factory.SessionThreadId &&
                rendered.GrainAreas is { Length: 0 }, ref failures);

            worker.ResetAsync(18).GetAwaiter().GetResult();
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

        public ILiveSimulationSession Create(int width, int height, uint seed)
        {
            CreatedThreadId = Environment.CurrentManagedThreadId;
            Session = new FakeSession(ThrowOnStep);
            SessionCreated.Set();
            return Session;
        }
    }

    private sealed class FakeSession(bool throwOnStep) : ILiveSimulationSession
    {
        internal int OwnerThreadId { get; } = Environment.CurrentManagedThreadId;
        private int _stepCount;
        internal int StepCount => Volatile.Read(ref _stepCount);
        internal int LastResetThreadId { get; private set; }
        internal int RenderThreadId { get; private set; }
        internal int GrainAreasThreadId { get; private set; }
        internal int DisposeThreadId { get; private set; }
        internal bool Disposed { get; private set; }

        public void SetParameters(double nucleationRate, double minimumVelocity, double maximumVelocity) { }
        public void Reset(uint seed) => LastResetThreadId = Environment.CurrentManagedThreadId;
        public void Step(double deltaTime)
        {
            if (throwOnStep) throw new InvalidOperationException("Injected worker failure.");
            Interlocked.Increment(ref _stepCount);
        }
        public SimulationMetrics GetMetrics() => new(StepCount * 0.001, StepCount, 0);
        public byte[] RenderRgba()
        {
            RenderThreadId = Environment.CurrentManagedThreadId;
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
            Disposed = true;
        }
    }
}
