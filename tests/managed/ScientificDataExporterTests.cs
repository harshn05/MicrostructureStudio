using System.Globalization;
using System.Text.Json;

namespace MicrostructureStudio;

internal static class ScientificDataExporterTests
{
    internal static int Run()
    {
        int failures = 0;
        var configuration = new RunConfiguration(
            1, 123456789, 10, 10, 0.000012, 35.0, 65.0,
            DateTimeOffset.Parse("2026-12-25T12:00:00+00:00", CultureInfo.InvariantCulture));
        var metrics = new RunMetrics(1.25, 3, 0.65);
        ulong[] areas = [2, 4, 0];

        var snapshot = ScientificDataExporter.CreateSnapshot(
            configuration, metrics, 10, 10, areas, 5,
            GrainHistogramConfiguration.FixedCount(2),
            GrainHistogramConfiguration.FixedCount(3),
            DateTimeOffset.Parse("2026-12-25T13:00:00+00:00", CultureInfo.InvariantCulture));

        areas[0] = 99;
        Check("export snapshot: source area array mutation does not alter captured grain metrics",
            snapshot.Statistics.Grains[0].AreaPixels == 2);

        CultureInfo originalCulture = CultureInfo.CurrentCulture;
        try
        {
            CultureInfo.CurrentCulture = CultureInfo.GetCultureInfo("de-DE");
            string csv = ScientificDataExporter.ToCsv(snapshot);
            string[] lines = csv.TrimEnd('\r', '\n').Split("\r\n");
            Check("CSV: header plus one row per grain including phantom",
                lines.Length == 4 && lines[0].StartsWith("GrainId,AreaPixels,DomainAreaFraction,"));
            Check("CSV: phantom row retained and marked",
                lines[3].StartsWith("2,0,0,0,0,true,"));
            Check("CSV: numeric values use invariant decimal point",
                lines[1].Contains("0.02", StringComparison.Ordinal) &&
                !lines[1].Contains("0,02", StringComparison.Ordinal));
            Check("CSV: run identity and coverage columns included",
                lines[0].Contains("HistoricalTransformedCoverageFraction") &&
                lines[0].Contains("Seed") &&
                lines[1].Contains("0.65"));
        }
        finally
        {
            CultureInfo.CurrentCulture = originalCulture;
        }

        string json = ScientificDataExporter.ToJson(snapshot);
        using JsonDocument document = JsonDocument.Parse(json);
        JsonElement root = document.RootElement;
        Check("JSON: format and schema version",
            root.GetProperty("Format").GetString() == ScientificDataExporter.FormatName &&
            root.GetProperty("SchemaVersion").GetInt32() == 1);
        Check("JSON: run identity and metrics grouped under Run",
            root.GetProperty("Run").GetProperty("Configuration").GetProperty("Seed").GetUInt32() == 123456789 &&
            root.GetProperty("Run").GetProperty("Metrics").GetProperty("HistoricalTransformedCoverageFraction").GetDouble() == 0.65 &&
            root.GetProperty("Run").GetProperty("TimeStepCount").GetInt32() == 5);
        Check("JSON: per-grain phantom retained",
            root.GetProperty("Statistics").GetProperty("Grains").GetArrayLength() == 3 &&
            root.GetProperty("Statistics").GetProperty("Grains")[2].GetProperty("AreaPixels").GetUInt64() == 0);
        Check("JSON: histogram configuration and bins included",
            root.GetProperty("Distributions").GetProperty("Area").GetProperty("ConfiguredBinCount").GetInt32() == 2 &&
            root.GetProperty("Distributions").GetProperty("EquivalentRadius").GetProperty("Bins").GetArrayLength() == 3);
        Check("JSON: metric definitions included",
            root.GetProperty("MetricDefinitions").TryGetProperty("HistoricalTransformedCoverage", out _));

        var empty = ScientificDataExporter.CreateSnapshot(
            configuration,
            new RunMetrics(0, 0, 0),
            10, 10, Array.Empty<ulong>(), 0,
            GrainHistogramConfiguration.FixedCount(2),
            GrainHistogramConfiguration.FixedCount(2));
        string emptyCsv = ScientificDataExporter.ToCsv(empty);
        string[] emptyLines = emptyCsv.TrimEnd('\r', '\n').Split("\r\n");
        using JsonDocument emptyJson = JsonDocument.Parse(ScientificDataExporter.ToJson(empty));
        Check("empty run: CSV emits header only and JSON preserves empty distributions",
            emptyLines.Length == 1 &&
            emptyJson.RootElement.GetProperty("Distributions").GetProperty("Area").GetProperty("Bins").GetArrayLength() == 0);

        bool mismatchRejected = false;
        try
        {
            _ = ScientificDataExporter.CreateSnapshot(
                configuration, metrics, 10, 10, new ulong[] { 1, 2 }, 0,
                GrainHistogramConfiguration.FixedCount(2),
                GrainHistogramConfiguration.FixedCount(2));
        }
        catch (ArgumentException) { mismatchRejected = true; }
        Check("snapshot: grain count mismatch rejected", mismatchRejected);

        return failures;

        void Check(string name, bool passed)
        {
            if (passed) Console.WriteLine($"PASS: {name}");
            else { failures++; Console.Error.WriteLine($"FAIL: {name}"); }
        }
    }
}
