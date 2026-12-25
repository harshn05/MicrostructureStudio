using MicrostructureStudio;
using System.Text.Json.Nodes;

const string validRecord = """
{
  "Configuration": {
    "SchemaVersion": 1,
    "Seed": 123456789,
    "Width": 800,
    "Height": 600,
    "NucleationRate": 0.000012,
    "MinimumVelocity": 35.0,
    "MaximumVelocity": 65.0,
    "CreatedUtc": "2026-12-25T00:00:00+00:00"
  },
  "TimeSteps": [0.1, 0.2],
  "Metrics": {
    "SimulationTime": 0.30000000000000004,
    "NucleusCount": 2,
    "Coverage": 0.25
  },
  "ReproducibilityNote": "Test fixture"
}
""";

int failures = 0;
Check("valid schema-v1 record", validRecord, true);
string legacyFixture = File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "Fixtures", "phase-1b-schema-v1.json"));
Check("legacy Phase 1B schema-v1 fixture", legacyFixture, true);
Check("unsupported version", validRecord.Replace("\"SchemaVersion\": 1", "\"SchemaVersion\": 2"), false);
Check("duplicate required property", validRecord.Replace("\"Width\": 800,", "\"Width\": 800, \"Width\": 800,"), false);
Check("invalid dimension", validRecord.Replace("\"Width\": 800", "\"Width\": 0"), false);
Check("non-UTC timestamp", validRecord.Replace("+00:00", "+05:30"), false);
Check("zero timestep", validRecord.Replace("0.1, 0.2", "0.0, 0.2"), false);
Check("timestep above native cap", validRecord.Replace("0.1, 0.2", "0.3, 0.2"), false);
Check("time sum mismatch", validRecord.Replace("0.30000000000000004", "0.3"), false);
Check("coverage outside range", validRecord.Replace("\"Coverage\": 0.25", "\"Coverage\": 1.1"), false);
Check("missing reproducibility note", WithoutProperty(validRecord, "ReproducibilityNote"), false);
Check("malformed JSON", "{", false);
failures += SimulationReplayTests.Run();
failures += SimulationWorkerTests.Run();
failures += SimulationSnapshotMailboxTests.Run();
failures += UiResponsivenessMonitorTests.Run();
failures += ManagedWorkloadObservationTests.Run();
failures += GrainStatisticsTests.Run();
failures += ScientificDataExporterTests.Run();

if (failures != 0)
{
    Console.Error.WriteLine($"{failures} managed validation test(s) failed.");
    return 1;
}

Console.WriteLine("All managed validation, replay and worker tests passed.");
return 0;

string WithoutProperty(string json, string propertyName)
{
    JsonObject root = JsonNode.Parse(json)!.AsObject();
    root.Remove(propertyName);
    return root.ToJsonString();
}

void Check(string name, string json, bool expectedValid)
{
    bool valid = SimulationRunRecordValidator.TryParse(json, out var record, out string error);
    if (valid != expectedValid || (valid && record is null) || (!valid && string.IsNullOrWhiteSpace(error)))
    {
        failures++;
        Console.Error.WriteLine($"FAIL: {name}: valid={valid}, error={error}");
        return;
    }

    Console.WriteLine($"PASS: {name}");
}
