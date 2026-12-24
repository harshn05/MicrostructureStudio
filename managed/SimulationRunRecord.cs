namespace MicrostructureStudio;

internal sealed record RunConfiguration(
    int SchemaVersion,
    uint Seed,
    int Width,
    int Height,
    double NucleationRate,
    double MinimumVelocity,
    double MaximumVelocity,
    DateTimeOffset CreatedUtc);

internal sealed record RunMetrics(
    double SimulationTime,
    int NucleusCount,
    double Coverage);

internal sealed record SimulationRunRecord(
    RunConfiguration Configuration,
    IReadOnlyList<double> TimeSteps,
    RunMetrics Metrics,
    string ReproducibilityNote);
