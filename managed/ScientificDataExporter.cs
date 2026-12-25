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

internal sealed record AnalysisRunSnapshot(
    AnalysisRunConfiguration Configuration,
    AnalysisRunMetrics Metrics,
    int TimeStepCount);

internal sealed record AnalysisExportSnapshot(
    string Format,
    int SchemaVersion,
    DateTimeOffset ExportedUtc,
    AnalysisRunSnapshot Run,
    GrainStatisticsSnapshot Statistics,
    GrainSizeDistributions Distributions,
    IReadOnlyDictionary<string, string> MetricDefinitions);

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
            new AnalysisRunSnapshot(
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
                timeStepCount),
            statistics,
            distributions,
            new Dictionary<string, string>
            {
                ["AreaPixels"] = "Current number of pixel centres owned by the grain; unit: pixel².",
                ["DomainAreaFraction"] = "Grain area divided by total domain pixels; dimensionless.",
                ["OwnedAreaShare"] = "Grain area divided by total currently owned pixels; dimensionless; null when no pixels are owned.",
                ["EquivalentRadiusPixels"] = "sqrt(AreaPixels / pi); unit: pixels.",
                ["CurrentOwnedDomainFraction"] = "Sum of current grain areas divided by total domain pixels; dimensionless.",
                ["HistoricalTransformedCoverage"] = "Fraction of pixels that have ever been transformed; historical metric, not current ownership.",
                ["NormalizedFrequency"] = "Bin grain count divided by positive-size grain count; dimensionless.",
                ["ProbabilityDensity"] = "Normalized frequency divided by bin width; inverse of the histogram coordinate unit."
            });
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
            "Seed", "NucleationRateNucleiPerPixelSquaredSecond",
            "MinimumVelocityPixelsPerSecond", "MaximumVelocityPixelsPerSecond"
        ];
        AppendRow(builder, headers);

        var c = snapshot.Run.Configuration;
        var m = snapshot.Run.Metrics;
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
