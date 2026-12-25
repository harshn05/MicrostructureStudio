using System.Globalization;
using System.Text;
using System.Text.Json;

namespace MicrostructureStudio;

internal sealed record AnalysisRunConfiguration(
    int SchemaVersion,
    uint Seed,
    int Width,
    int Height,
    double NucleationRate,
    double MinimumVelocity,
    double MaximumVelocity,
    DateTimeOffset CreatedUtc);

internal sealed record AnalysisRunMetrics(
    double SimulationTimeSeconds,
    int NucleusCount,
    double HistoricalTransformedCoverageFraction,
    double CurrentOwnedDomainFraction);

internal sealed record AnalysisExportSnapshot(
    string Format,
    int SchemaVersion,
    DateTimeOffset ExportedUtc,
    AnalysisRunConfiguration Configuration,
    AnalysisRunMetrics Metrics,
    int TimeStepCount,
    GrainStatisticsSnapshot Statistics,
    GrainSizeDistributions Distributions);

internal static class ScientificDataExporter
{
    internal const string FormatName = "MicrostructureStudio.AnalysisExport";

    internal static AnalysisExportSnapshot CreateSnapshot(
        RunConfiguration configuration,
        RunMetrics runMetrics,
        int width,
        int height,
        IReadOnlyList<ulong> areaPixels,
        int timeStepCount,
        GrainHistogramConfiguration areaHistogram,
        GrainHistogramConfiguration radiusHistogram,
        DateTimeOffset? exportedUtc = null)
    {
        ArgumentNullException.ThrowIfNull(configuration);
        ArgumentNullException.ThrowIfNull(runMetrics);
        ArgumentNullException.ThrowIfNull(areaPixels);
        if (timeStepCount < 0)
            throw new ArgumentOutOfRangeException(nameof(timeStepCount));
        if (areaPixels.Count != runMetrics.NucleusCount)
            throw new ArgumentException("Grain area count must equal the run's nucleus count.", nameof(areaPixels));

        // Copy caller-owned input before deriving any export data.
        ulong[] stableAreas = areaPixels.ToArray();
        GrainStatisticsSnapshot statistics = GrainStatisticsCalculator.Calculate(
            width, height, stableAreas, runMetrics.Coverage);
        GrainSizeDistributions distributions = GrainSizeHistogramCalculator.Calculate(
            stableAreas, areaHistogram, radiusHistogram);

        return new AnalysisExportSnapshot(
            FormatName,
            1,
            (exportedUtc ?? DateTimeOffset.UtcNow).ToUniversalTime(),
            new AnalysisRunConfiguration(
                configuration.SchemaVersion,
                configuration.Seed,
                configuration.Width,
                configuration.Height,
                configuration.NucleationRate,
                configuration.MinimumVelocity,
                configuration.MaximumVelocity,
                configuration.CreatedUtc.ToUniversalTime()),
            new AnalysisRunMetrics(
                runMetrics.SimulationTime,
                runMetrics.NucleusCount,
                statistics.HistoricalTransformedCoverage,
                statistics.CurrentOwnedDomainFraction),
            timeStepCount,
            statistics,
            distributions);
    }

    internal static string ToJson(AnalysisExportSnapshot snapshot)
    {
        ArgumentNullException.ThrowIfNull(snapshot);
        return JsonSerializer.Serialize(snapshot, new JsonSerializerOptions
        {
            WriteIndented = true
        });
    }

    internal static string ToCsv(AnalysisExportSnapshot snapshot)
    {
        ArgumentNullException.ThrowIfNull(snapshot);
        var builder = new StringBuilder();
        string[] headers =
        [
            "GrainId", "AreaPixels", "DomainAreaFraction", "OwnedAreaShare",
            "EquivalentRadiusPixels", "IsPhantom", "SimulationTimeSeconds",
            "NucleusCount", "HistoricalTransformedCoverageFraction",
            "CurrentOwnedDomainFraction", "DomainWidthPixels", "DomainHeightPixels",
            "Seed", "NucleationRateNucleiPerPixelSecond",
            "MinimumVelocityPixelsPerSecond", "MaximumVelocityPixelsPerSecond"
        ];
        AppendRow(builder, headers);

        var c = snapshot.Configuration;
        var m = snapshot.Metrics;
        foreach (GrainMetric grain in snapshot.Statistics.Grains)
        {
            string[] fields =
            [
                grain.GrainId.ToString(CultureInfo.InvariantCulture),
                grain.AreaPixels.ToString(CultureInfo.InvariantCulture),
                Format(grain.DomainAreaFraction),
                grain.OwnedAreaShare.HasValue ? Format(grain.OwnedAreaShare.Value) : "",
                Format(grain.EquivalentRadiusPixels),
                (grain.AreaPixels == 0).ToString().ToLowerInvariant(),
                Format(m.SimulationTimeSeconds),
                m.NucleusCount.ToString(CultureInfo.InvariantCulture),
                Format(m.HistoricalTransformedCoverageFraction),
                Format(m.CurrentOwnedDomainFraction),
                c.Width.ToString(CultureInfo.InvariantCulture),
                c.Height.ToString(CultureInfo.InvariantCulture),
                c.Seed.ToString(CultureInfo.InvariantCulture),
                Format(c.NucleationRate),
                Format(c.MinimumVelocity),
                Format(c.MaximumVelocity)
            ];
            AppendRow(builder, fields);
        }

        return builder.ToString();
    }

    private static string Format(double value) => value.ToString("R", CultureInfo.InvariantCulture);

    private static void AppendRow(StringBuilder builder, IEnumerable<string> fields)
    {
        builder.AppendJoin(",", fields.Select(Escape));
        builder.Append("\r\n");
    }

    private static string Escape(string value)
    {
        if (value.IndexOfAny([',', '"', '\r', '\n']) < 0)
            return value;
        return "\"" + value.Replace("\"", "\"\"") + "\"";
    }
}
