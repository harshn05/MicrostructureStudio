using MicrostructureStudio;

internal static class SimulationSnapshotMailboxTests
{
    internal static int Run()
    {
        int failures = 0;
        var mailbox = new LatestSimulationSnapshotMailbox();
        mailbox.Reset(7);

        SimulationWorkerSnapshot first = Snapshot(7, 1);
        SimulationWorkerSnapshot latest = Snapshot(7, 2);
        Check("mailbox accepts active generation", mailbox.Publish(first), ref failures);
        Check("mailbox replaces pending snapshot", mailbox.Publish(latest), ref failures);
        Check("mailbox remains capacity one", mailbox.HasPending, ref failures);
        Check("mailbox returns newest snapshot", mailbox.TryTake(out var taken) &&
            ReferenceEquals(taken, latest), ref failures);
        Check("mailbox is empty after consume", !mailbox.HasPending, ref failures);
        Check("mailbox rejects stale generation", !mailbox.Publish(Snapshot(6, 3)), ref failures);

        mailbox.Publish(Snapshot(7, 4));
        mailbox.Reset(8);
        Check("generation reset discards pending old frame", !mailbox.HasPending, ref failures);
        Check("generation reset rejects old frame", !mailbox.Publish(Snapshot(7, 5)), ref failures);
        Check("generation reset accepts new frame", mailbox.Publish(Snapshot(8, 6)), ref failures);
        SnapshotMailboxDiagnostics diagnostics = mailbox.Diagnostics;
        Check("mailbox diagnostics distinguish accepted, replaced, consumed and stale frames",
            diagnostics == new SnapshotMailboxDiagnostics(3, 1, 1, 2), ref failures);

        SimulationWorkerSnapshot valid = Snapshot(8, 7);
        Check("frame validator accepts matching RGBA frame",
            SimulationFrameValidator.IsValid(valid, 8, 4, 3), ref failures);
        Check("frame validator rejects stale generation",
            !SimulationFrameValidator.IsValid(valid, 7, 4, 3), ref failures);
        Check("frame validator rejects wrong dimensions",
            !SimulationFrameValidator.IsValid(valid, 8, 3, 3), ref failures);
        Check("frame validator rejects short stride",
            !SimulationFrameValidator.IsValid(valid with { Stride = 15 }, 8, 4, 3), ref failures);
        Check("frame validator rejects incorrect byte length",
            !SimulationFrameValidator.IsValid(valid with { RgbaFrame = new byte[47] }, 8, 4, 3), ref failures);
        Check("frame validator rejects invalid dimensions",
            !SimulationFrameValidator.IsValid(valid, 8, 0, 3), ref failures);

        return failures;
    }

    private static SimulationWorkerSnapshot Snapshot(long generation, long sequence) =>
        new(generation, 4, 3, 16, sequence,
            new RunConfiguration(1, 1, 4, 3, 1, 1, 1, DateTimeOffset.UtcNow),
            SimulationWorkerState.Paused, new SimulationMetrics(0, 0, 0),
            Array.Empty<double>(), new byte[48]);

    private static void Check(string name, bool passed, ref int failures)
    {
        Console.WriteLine($"{(passed ? "PASS" : "FAIL")}: {name}");
        if (!passed) failures++;
    }
}
