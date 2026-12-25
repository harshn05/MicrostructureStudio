using System.Diagnostics;

namespace MicrostructureStudio;

internal static class UiResponsivenessMonitorTests
{
    internal static int Run()
    {
        int failures = 0;
        var monitor = new UiResponsivenessMonitor(TimeSpan.FromMilliseconds(1));
        monitor.StartHeartbeatSchedule(Stopwatch.GetTimestamp());
        Thread.Sleep(5);
        monitor.RecordHeartbeat(Stopwatch.GetTimestamp());
        UiResponsivenessDiagnostics heartbeat = monitor.Diagnostics;
        Check("UI heartbeat records callbacks", heartbeat.HeartbeatCount == 1, ref failures);
        Check("UI heartbeat records scheduling delay", heartbeat.HeartbeatDelayMaximumMilliseconds > 0, ref failures);
        var deterministic = new UiResponsivenessMonitor(TimeSpan.FromMilliseconds(10));
        long scheduleStart = Stopwatch.GetTimestamp();
        long intervalTicks = (long)Math.Ceiling(0.010 * Stopwatch.Frequency);
        deterministic.StartHeartbeatSchedule(scheduleStart);
        deterministic.RecordHeartbeat(scheduleStart + intervalTicks);
        Check("UI heartbeat due-time callback has zero scheduling delay",
            deterministic.Diagnostics.HeartbeatDelayMaximumMilliseconds == 0, ref failures);
        long firstCallback = scheduleStart + (2 * intervalTicks) + (long)(0.005 * Stopwatch.Frequency);
        deterministic.RecordHeartbeat(firstCallback);
        Check("UI heartbeat reports a late callback relative to its due time",
            Math.Abs(deterministic.Diagnostics.HeartbeatDelayTotalMilliseconds - 5.0) < 0.1, ref failures);
        deterministic.RecordHeartbeat(firstCallback + intervalTicks);
        Check("UI heartbeat does not carry forward a previous callback phase offset",
            Math.Abs(deterministic.Diagnostics.HeartbeatDelayTotalMilliseconds - 5.0) < 0.1, ref failures);

        long published = Stopwatch.GetTimestamp();
        Thread.Sleep(5);
        long applicationStarted = Stopwatch.GetTimestamp();
        monitor.RecordSnapshotApplied(published, 0.25, applicationStarted);
        UiResponsivenessDiagnostics snapshot = monitor.Diagnostics;
        Check("UI snapshot application count increments", snapshot.SnapshotAppliedCount == 1, ref failures);
        Check("UI snapshot application duration is accumulated", snapshot.SnapshotApplicationTotalMilliseconds >= 0.25, ref failures);
        Check("UI snapshot age is measured at application start", snapshot.SnapshotAgeMaximumMilliseconds >= 4, ref failures);
        Check("UI diagnostics keep heartbeat and frame counts separate",
            snapshot.HeartbeatCount == 1 && snapshot.SnapshotAppliedCount == 1, ref failures);

        bool rejected = false;
        try
        {
            monitor.RecordSnapshotApplied(0, 0, Stopwatch.GetTimestamp());
        }
        catch (ArgumentOutOfRangeException)
        {
            rejected = true;
        }
        Check("UI diagnostics reject missing publication timestamps", rejected, ref failures);
        return failures;
    }

    private static void Check(string name, bool passed, ref int failures)
    {
        Console.WriteLine($"{(passed ? "PASS" : "FAIL")}: {name}");
        if (!passed) failures++;
    }
}
