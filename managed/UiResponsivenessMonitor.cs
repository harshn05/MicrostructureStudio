using System.Diagnostics;

namespace MicrostructureStudio;

public sealed record UiResponsivenessDiagnostics(
    long HeartbeatCount,
    double HeartbeatDelayTotalMilliseconds,
    double HeartbeatDelayMaximumMilliseconds,
    long SnapshotAppliedCount,
    double SnapshotApplicationTotalMilliseconds,
    double SnapshotApplicationMaximumMilliseconds,
    double SnapshotAgeTotalMilliseconds,
    double SnapshotAgeMaximumMilliseconds);

/// <summary>
/// UI-thread-owned, monotonic diagnostics for dispatcher scheduling and frame presentation.
/// This type does not schedule work and does not interact with the simulation worker.
/// </summary>
internal sealed class UiResponsivenessMonitor
{
    private readonly long _heartbeatIntervalTicks;
    private long _nextHeartbeatDue;
    private long _heartbeatCount;
    private double _heartbeatDelayTotalMilliseconds;
    private double _heartbeatDelayMaximumMilliseconds;
    private long _snapshotAppliedCount;
    private double _snapshotApplicationTotalMilliseconds;
    private double _snapshotApplicationMaximumMilliseconds;
    private double _snapshotAgeTotalMilliseconds;
    private double _snapshotAgeMaximumMilliseconds;

    internal UiResponsivenessMonitor(TimeSpan heartbeatInterval)
    {
        if (heartbeatInterval <= TimeSpan.Zero)
            throw new ArgumentOutOfRangeException(nameof(heartbeatInterval));

        _heartbeatIntervalTicks = checked((long)Math.Ceiling(
            heartbeatInterval.TotalSeconds * Stopwatch.Frequency));
        _nextHeartbeatDue = 0;
    }

    internal void StartHeartbeatSchedule(long timestamp)
    {
        if (timestamp <= 0)
            throw new ArgumentOutOfRangeException(nameof(timestamp));

        _nextHeartbeatDue = checked(timestamp + _heartbeatIntervalTicks);
    }

    internal UiResponsivenessDiagnostics Diagnostics => new(
        _heartbeatCount,
        _heartbeatDelayTotalMilliseconds,
        _heartbeatDelayMaximumMilliseconds,
        _snapshotAppliedCount,
        _snapshotApplicationTotalMilliseconds,
        _snapshotApplicationMaximumMilliseconds,
        _snapshotAgeTotalMilliseconds,
        _snapshotAgeMaximumMilliseconds);

    internal void RecordHeartbeat(long timestamp)
    {
        double delay = Stopwatch.GetElapsedTime(_nextHeartbeatDue, timestamp).TotalMilliseconds;
        if (delay < 0)
            delay = 0;

        _heartbeatCount++;
        _heartbeatDelayTotalMilliseconds += delay;
        _heartbeatDelayMaximumMilliseconds = Math.Max(_heartbeatDelayMaximumMilliseconds, delay);

        // DispatcherTimer schedules its next interval from the current callback.
        // Measure lateness against that cadence rather than a fixed wall-clock grid,
        // which would report a permanent phase offset as delay on every tick.
        _nextHeartbeatDue = checked(timestamp + _heartbeatIntervalTicks);
    }

    internal void RecordSnapshotApplied(long publicationTimestamp, double applicationMilliseconds, long applicationStarted)
    {
        if (publicationTimestamp <= 0)
            throw new ArgumentOutOfRangeException(nameof(publicationTimestamp));
        if (!double.IsFinite(applicationMilliseconds) || applicationMilliseconds < 0)
            throw new ArgumentOutOfRangeException(nameof(applicationMilliseconds));

        double age = Stopwatch.GetElapsedTime(publicationTimestamp, applicationStarted).TotalMilliseconds;
        if (age < 0)
            throw new InvalidOperationException("Snapshot publication timestamp is ahead of the UI clock.");

        _snapshotAppliedCount++;
        _snapshotApplicationTotalMilliseconds += applicationMilliseconds;
        _snapshotApplicationMaximumMilliseconds = Math.Max(
            _snapshotApplicationMaximumMilliseconds, applicationMilliseconds);
        _snapshotAgeTotalMilliseconds += age;
        _snapshotAgeMaximumMilliseconds = Math.Max(_snapshotAgeMaximumMilliseconds, age);
    }
}
