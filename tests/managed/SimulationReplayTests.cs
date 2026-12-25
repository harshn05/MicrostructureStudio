using MicrostructureStudio;

internal static class SimulationReplayTests
{
    internal static int Run()
    {
        int failures = 0;
        var expected = new RunMetrics(0.30000000000000004, 2, 0.25);
        var config = new RunConfiguration(1, 123456789, 800, 600, 0.000012, 35.0, 65.0,
            DateTimeOffset.Parse("2026-12-25T00:00:00+00:00"));
        var record = new ValidatedSimulationRunRecord(config, [0.1, 0.2], expected, "test");

        var factory = new FakeFactory(new RunMetrics(0.30000000000000004, 2, 0.25));
        var service = new SimulationReplayService(factory);
        ReplayResult success = service.Replay(record);
        Check("replay metrics match", success.Succeeded, ref failures);
        Check("replay uses recorded dimensions and seed", factory.LastWidth == 800 &&
            factory.LastHeight == 600 && factory.LastSeed == 123456789, ref failures);
        Check("replay preserves timestep order", factory.Session!.Steps.SequenceEqual([0.1, 0.2]), ref failures);
        Check("temporary replay session disposed", factory.Session.Disposed, ref failures);

        var mismatchFactory = new FakeFactory(new RunMetrics(0.30000000000000004, 3, 0.3));
        ReplayResult mismatch = new SimulationReplayService(mismatchFactory).Replay(record);
        Check("replay reports metric mismatch", mismatch.Status == ReplayStatus.Mismatch &&
            mismatch.Diagnostics.Count == 2, ref failures);
        Check("mismatch session disposed", mismatchFactory.Session!.Disposed, ref failures);

        var failingFactory = new FakeFactory(new RunMetrics(0, 0, 0)) { ThrowOnStep = true };
        ReplayResult failed = new SimulationReplayService(failingFactory).Replay(record);
        Check("native/session failure reported", failed.Status == ReplayStatus.Failed, ref failures);
        Check("failed replay session disposed", failingFactory.Session!.Disposed, ref failures);

        var zeroRecord = new ValidatedSimulationRunRecord(config,
            Array.Empty<double>(), new RunMetrics(0, 0, 0), "zero step");
        var zeroFactory = new FakeFactory(new RunMetrics(0, 0, 0));
        ReplayResult zero = new SimulationReplayService(zeroFactory).Replay(zeroRecord);
        Check("zero-step replay", zero.Succeeded && zeroFactory.Session!.Steps.Count == 0, ref failures);
        Check("zero-step session disposed", zeroFactory.Session!.Disposed, ref failures);

        return failures;
    }

    private static void Check(string name, bool passed, ref int failures)
    {
        Console.WriteLine($"{(passed ? "PASS" : "FAIL")}: {name}");
        if (!passed) failures++;
    }

    private sealed class FakeFactory(RunMetrics metrics) : ISimulationReplaySessionFactory
    {
        internal FakeSession? Session { get; private set; }
        internal int LastWidth { get; private set; }
        internal int LastHeight { get; private set; }
        internal uint LastSeed { get; private set; }
        internal bool ThrowOnStep { get; init; }

        public ISimulationReplaySession Create(int width, int height, uint seed)
        {
            LastWidth = width;
            LastHeight = height;
            LastSeed = seed;
            Session = new FakeSession(metrics, ThrowOnStep);
            return Session;
        }
    }

    private sealed class FakeSession(RunMetrics metrics, bool throwOnStep) : ISimulationReplaySession
    {
        internal List<double> Steps { get; } = [];
        internal bool Disposed { get; private set; }

        public void SetParameters(double nucleationRate, double minimumVelocity, double maximumVelocity) { }
        public void Step(double deltaTime)
        {
            if (throwOnStep) throw new InvalidOperationException("Injected test failure.");
            Steps.Add(deltaTime);
        }
        public double GetSimulationTime() => metrics.SimulationTime;
        public int GetNucleusCount() => metrics.NucleusCount;
        public double GetCoverage() => metrics.Coverage;
        public void Dispose() => Disposed = true;
    }
}
