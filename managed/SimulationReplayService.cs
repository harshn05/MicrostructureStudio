namespace MicrostructureStudio;

internal enum ReplayStatus
{
    Success,
    Mismatch,
    Failed
}

internal sealed record ReplayResult(
    ReplayStatus Status,
    double ActualSimulationTime,
    int ActualNucleusCount,
    double ActualCoverage,
    IReadOnlyList<string> Diagnostics)
{
    internal bool Succeeded => Status == ReplayStatus.Success;
}

internal interface ISimulationReplaySession : IDisposable
{
    void SetParameters(double nucleationRate, double minimumVelocity, double maximumVelocity);
    void Step(double deltaTime);
    double GetSimulationTime();
    int GetNucleusCount();
    double GetCoverage();
}

internal interface ISimulationReplaySessionFactory
{
    ISimulationReplaySession Create(int width, int height, uint seed);
}

internal sealed class NativeSimulationReplaySessionFactory : ISimulationReplaySessionFactory
{
    public ISimulationReplaySession Create(int width, int height, uint seed)
    {
        SimulationSafeHandle? handle = NativeMethods.Create(width, height, seed);
        if (handle is null)
            throw new InvalidOperationException("The native engine could not create a replay simulation.");

        return new NativeSimulationReplaySession(handle);
    }
}

internal sealed class NativeSimulationReplaySession : ISimulationReplaySession
{
    private readonly SimulationSafeHandle _handle;

    internal NativeSimulationReplaySession(SimulationSafeHandle handle) => _handle = handle;

    public void SetParameters(double nucleationRate, double minimumVelocity, double maximumVelocity) =>
        NativeMethods.SetParameters(_handle, nucleationRate, minimumVelocity, maximumVelocity);

    public void Step(double deltaTime) => NativeMethods.Step(_handle, deltaTime);

    public double GetSimulationTime() => NativeMethods.GetSimulationTime(_handle);

    public int GetNucleusCount() => NativeMethods.GetNucleusCount(_handle);

    public double GetCoverage() => NativeMethods.GetCoverage(_handle);

    public void Dispose() => _handle.Dispose();
}

internal sealed class SimulationReplayService
{
    internal const double CoverageTolerance = 1e-12;

    private readonly ISimulationReplaySessionFactory _factory;

    internal SimulationReplayService(ISimulationReplaySessionFactory factory) =>
        _factory = factory ?? throw new ArgumentNullException(nameof(factory));

    internal ReplayResult Replay(ValidatedSimulationRunRecord record)
    {
        ArgumentNullException.ThrowIfNull(record);

        try
        {
            using ISimulationReplaySession simulation = _factory.Create(
                record.Configuration.Width,
                record.Configuration.Height,
                record.Configuration.Seed);

            simulation.SetParameters(
                record.Configuration.NucleationRate,
                record.Configuration.MinimumVelocity,
                record.Configuration.MaximumVelocity);

            foreach (double deltaTime in record.TimeSteps)
                simulation.Step(deltaTime);

            double actualTime = simulation.GetSimulationTime();
            int actualNuclei = simulation.GetNucleusCount();
            double actualCoverage = simulation.GetCoverage();

            var diagnostics = new List<string>();
            if (!double.IsFinite(actualTime) || actualTime != record.Metrics.SimulationTime)
                diagnostics.Add($"Simulation time mismatch: expected {record.Metrics.SimulationTime:R}, actual {actualTime:R}.");
            if (actualNuclei != record.Metrics.NucleusCount)
                diagnostics.Add($"Nucleus count mismatch: expected {record.Metrics.NucleusCount}, actual {actualNuclei}.");
            if (!double.IsFinite(actualCoverage) ||
                Math.Abs(actualCoverage - record.Metrics.Coverage) > CoverageTolerance)
                diagnostics.Add($"Coverage mismatch: expected {record.Metrics.Coverage:R}, actual {actualCoverage:R}, tolerance {CoverageTolerance:R}.");

            return new ReplayResult(
                diagnostics.Count == 0 ? ReplayStatus.Success : ReplayStatus.Mismatch,
                actualTime,
                actualNuclei,
                actualCoverage,
                diagnostics.AsReadOnly());
        }
        catch (Exception ex)
        {
            return new ReplayResult(
                ReplayStatus.Failed,
                double.NaN,
                -1,
                double.NaN,
                Array.AsReadOnly(new[] { $"Replay failed: {ex.Message}" }));
        }
    }
}
