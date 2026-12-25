using MicrostructureStudio;

internal static class ManagedWorkloadObservationTests
{
    internal static int Run()
    {
        int failures = 0;
        var workerStart = new SimulationWorkerDiagnostics(10, 12, 3, 10, 2, 10, 8, 2, 10, 20, 5, 10);
        var workerEnd = new SimulationWorkerDiagnostics(70, 72, 3, 70, 14, 70, 48, 2, 70, 140, 5, 70);
        var mailboxStart = new SnapshotMailboxDiagnostics(10, 2, 8, 0);
        var mailboxEnd = new SnapshotMailboxDiagnostics(70, 40, 30, 0);
        var uiStart = new UiResponsivenessDiagnostics(10, 5, 2, 8, 4, 1, 16, 3);
        var uiEnd = new UiResponsivenessDiagnostics(310, 65, 2, 208, 24, 1, 416, 3);
        var report = new ManagedWorkloadObservation(
            DateTimeOffset.Parse("2026-12-25T10:00:00Z"),
            DateTimeOffset.Parse("2026-12-25T10:00:30Z"),
            1000, 1000 + 30 * System.Diagnostics.Stopwatch.Frequency,
            800, 600, 12345, 0.000012, 35, 65, "abc123",
            workerStart, workerEnd, mailboxStart, mailboxEnd, uiStart, uiEnd);
        string csv = report.ToCsv();

        Check(csv.Contains("\"worker_steps_per_second\",\"2\",\"steps/s\"", StringComparison.Ordinal),
            "worker throughput is calculated independently", ref failures);
        Check(csv.Contains("\"ui_snapshots_applied\",\"200\",\"snapshots\"", StringComparison.Ordinal),
            "UI presentation count is independent of worker steps", ref failures);
        Check(csv.Contains("\"mailbox_replaced_pending\",\"38\",\"snapshots\"", StringComparison.Ordinal),
            "mailbox replacements are separately counted", ref failures);
        Check(csv.Contains("\"source_revision\",\"abc123\"", StringComparison.Ordinal),
            "source revision is included", ref failures);
        Check(csv.Split('\n', StringSplitOptions.RemoveEmptyEntries).All(line => CountCsvFields(line) == 4),
            "CSV rows have a stable four-column schema", ref failures);
        return failures;
    }


    private static int CountCsvFields(string line)
    {
        bool quoted = false;
        int fields = 1;
        for (int i = 0; i < line.Length; i++)
        {
            if (line[i] == '"')
            {
                if (quoted && i + 1 < line.Length && line[i + 1] == '"')
                    i++;
                else
                    quoted = !quoted;
            }
            else if (line[i] == ',' && !quoted)
            {
                fields++;
            }
        }
        return quoted ? -1 : fields;
    }

    private static void Check(bool condition, string name, ref int failures)
    {
        if (condition)
            Console.WriteLine($"PASS: {name}");
        else
        {
            failures++;
            Console.Error.WriteLine($"FAIL: {name}");
        }
    }
}
