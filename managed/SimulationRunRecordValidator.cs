using System.Globalization;
using System.Text.Json;

namespace MicrostructureStudio;

internal sealed record ValidatedSimulationRunRecord(
    RunConfiguration Configuration,
    IReadOnlyList<double> TimeSteps,
    RunMetrics Metrics,
    string ReproducibilityNote);

internal static class SimulationRunRecordValidator
{
    internal const int MaximumInputBytes = 64 * 1024 * 1024;
    internal const int MaximumTimeSteps = 2_000_000;
    private const int MaximumDimension = 8192;
    private const double MaximumNucleationRate = 0.001;
    private const double MinimumVelocity = 0.1;
    private const double MaximumVelocity = 10_000.0;
    private const double MaximumTimeStep = 0.25;

    internal static bool TryParse(
        string json,
        out ValidatedSimulationRunRecord? record,
        out string error)
    {
        record = null;
        error = string.Empty;

        if (json is null)
        {
            error = "Run record is empty.";
            return false;
        }

        if (System.Text.Encoding.UTF8.GetByteCount(json) > MaximumInputBytes)
        {
            error = $"Run record exceeds the {MaximumInputBytes} byte limit.";
            return false;
        }

        try
        {
            using JsonDocument document = JsonDocument.Parse(
                json,
                new JsonDocumentOptions { MaxDepth = 64 });

            if (document.RootElement.ValueKind != JsonValueKind.Object)
                return Fail("The run record root must be a JSON object.", out error);

            if (!HasNoDuplicateProperties(document.RootElement, out error))
                return false;

            JsonElement root = document.RootElement;
            if (!TryGetObject(root, "Configuration", out JsonElement configuration, out error) ||
                !TryGetObject(root, "Metrics", out JsonElement metrics, out error))
                return false;

            if (!TryGetInt32(configuration, "SchemaVersion", out int schemaVersion, out error))
                return false;
            if (schemaVersion != 1)
                return Fail($"Unsupported run-record schema version: {schemaVersion}. Only version 1 is supported.", out error);

            if (!TryGetUInt32(configuration, "Seed", out uint seed, out error) ||
                !TryGetInt32(configuration, "Width", out int width, out error) ||
                !TryGetInt32(configuration, "Height", out int height, out error) ||
                !TryGetDouble(configuration, "NucleationRate", out double rate, out error) ||
                !TryGetDouble(configuration, "MinimumVelocity", out double minimumVelocity, out error) ||
                !TryGetDouble(configuration, "MaximumVelocity", out double maximumVelocity, out error) ||
                !TryGetUtcTimestamp(configuration, "CreatedUtc", out DateTimeOffset createdUtc, out error))
                return false;

            if (width < 1 || width > MaximumDimension || height < 1 || height > MaximumDimension)
                return Fail($"Dimensions must be within [1, {MaximumDimension}].", out error);
            if (rate < 0.0 || rate > MaximumNucleationRate)
                return Fail($"NucleationRate must be within [0, {MaximumNucleationRate}].", out error);
            if (minimumVelocity < MinimumVelocity || minimumVelocity > MaximumVelocity ||
                maximumVelocity < MinimumVelocity || maximumVelocity > MaximumVelocity ||
                minimumVelocity > maximumVelocity)
                return Fail($"Velocities must satisfy {MinimumVelocity} <= MinimumVelocity <= MaximumVelocity <= {MaximumVelocity}.", out error);

            if (!root.TryGetProperty("TimeSteps", out JsonElement stepsElement) ||
                stepsElement.ValueKind != JsonValueKind.Array)
                return Fail("TimeSteps is required and must be an array.", out error);

            if (stepsElement.GetArrayLength() > MaximumTimeSteps)
                return Fail($"TimeSteps exceeds the {MaximumTimeSteps} step limit.", out error);

            var timeSteps = new double[stepsElement.GetArrayLength()];
            double accumulatedTime = 0.0;
            int index = 0;
            foreach (JsonElement stepElement in stepsElement.EnumerateArray())
            {
                if (stepElement.ValueKind != JsonValueKind.Number ||
                    !stepElement.TryGetDouble(out double step) ||
                    !double.IsFinite(step) || step <= 0.0 || step > MaximumTimeStep)
                    return Fail($"TimeSteps[{index}] must be finite and within (0, {MaximumTimeStep}].", out error);

                timeSteps[index++] = step;
                accumulatedTime += step;
                if (!double.IsFinite(accumulatedTime))
                    return Fail("The accumulated timestep total is not finite.", out error);
            }

            if (!TryGetDouble(metrics, "SimulationTime", out double simulationTime, out error) ||
                !TryGetInt32(metrics, "NucleusCount", out int nucleusCount, out error) ||
                !TryGetDouble(metrics, "Coverage", out double coverage, out error))
                return false;

            if (!double.IsFinite(simulationTime) || simulationTime < 0.0)
                return Fail("Metrics.SimulationTime must be finite and non-negative.", out error);
            if (nucleusCount < 0)
                return Fail("Metrics.NucleusCount must be non-negative.", out error);
            if (!double.IsFinite(coverage) || coverage < 0.0 || coverage > 1.0)
                return Fail("Metrics.Coverage must be finite and within [0, 1].", out error);
            if (accumulatedTime != simulationTime)
                return Fail("Metrics.SimulationTime does not exactly match the ordered binary64 sum of TimeSteps.", out error);

            if (!root.TryGetProperty("ReproducibilityNote", out JsonElement noteElement) ||
                noteElement.ValueKind != JsonValueKind.String ||
                noteElement.GetString() is not string note)
                return Fail("ReproducibilityNote is required and must be a string.", out error);

            var runConfiguration = new RunConfiguration(
                schemaVersion, seed, width, height, rate,
                minimumVelocity, maximumVelocity, createdUtc);
            var runMetrics = new RunMetrics(simulationTime, nucleusCount, coverage);

            record = new ValidatedSimulationRunRecord(
                runConfiguration, Array.AsReadOnly(timeSteps), runMetrics, note);
            return true;
        }
        catch (JsonException ex)
        {
            return Fail($"Malformed JSON: {ex.Message}", out error);
        }
        catch (FormatException ex)
        {
            return Fail($"Invalid run-record value: {ex.Message}", out error);
        }
        catch (OverflowException)
        {
            return Fail("A run-record numeric value is outside the supported range.", out error);
        }
    }

    private static bool HasNoDuplicateProperties(JsonElement element, out string error)
    {
        error = string.Empty;
        if (element.ValueKind == JsonValueKind.Object)
        {
            var names = new HashSet<string>(StringComparer.Ordinal);
            foreach (JsonProperty property in element.EnumerateObject())
            {
                if (!names.Add(property.Name))
                    return Fail($"Duplicate JSON property: {property.Name}.", out error);
                if (!HasNoDuplicateProperties(property.Value, out error))
                    return false;
            }
        }
        else if (element.ValueKind == JsonValueKind.Array)
        {
            foreach (JsonElement item in element.EnumerateArray())
                if (!HasNoDuplicateProperties(item, out error))
                    return false;
        }

        return true;
    }

    private static bool TryGetObject(JsonElement parent, string name, out JsonElement value, out string error)
    {
        if (parent.TryGetProperty(name, out value) && value.ValueKind == JsonValueKind.Object)
        {
            error = string.Empty;
            return true;
        }
        return Fail($"{name} is required and must be an object.", out error);
    }

    private static bool TryGetInt32(JsonElement parent, string name, out int value, out string error)
    {
        if (parent.TryGetProperty(name, out JsonElement element) &&
            element.ValueKind == JsonValueKind.Number && element.TryGetInt32(out value))
        {
            error = string.Empty;
            return true;
        }
        value = default;
        return Fail($"{name} is required and must be a 32-bit integer.", out error);
    }

    private static bool TryGetUInt32(JsonElement parent, string name, out uint value, out string error)
    {
        if (parent.TryGetProperty(name, out JsonElement element) &&
            element.ValueKind == JsonValueKind.Number && element.TryGetUInt32(out value))
        {
            error = string.Empty;
            return true;
        }
        value = default;
        return Fail($"{name} is required and must be an unsigned 32-bit integer.", out error);
    }

    private static bool TryGetDouble(JsonElement parent, string name, out double value, out string error)
    {
        if (parent.TryGetProperty(name, out JsonElement element) &&
            element.ValueKind == JsonValueKind.Number && element.TryGetDouble(out value) &&
            double.IsFinite(value))
        {
            error = string.Empty;
            return true;
        }
        value = default;
        return Fail($"{name} is required and must be a finite number.", out error);
    }

    private static bool TryGetUtcTimestamp(
        JsonElement parent, string name, out DateTimeOffset value, out string error)
    {
        if (parent.TryGetProperty(name, out JsonElement element) &&
            element.ValueKind == JsonValueKind.String &&
            DateTimeOffset.TryParse(element.GetString(), CultureInfo.InvariantCulture,
                DateTimeStyles.RoundtripKind, out value) &&
            value.Offset == TimeSpan.Zero)
        {
            error = string.Empty;
            return true;
        }
        value = default;
        return Fail($"{name} is required and must be a valid UTC timestamp (zero offset).", out error);
    }

    private static bool Fail(string message, out string error)
    {
        error = message;
        return false;
    }
}
