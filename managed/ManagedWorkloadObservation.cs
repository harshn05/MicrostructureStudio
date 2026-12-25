using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;

namespace MicrostructureStudio;

internal sealed record ManagedWorkloadObservation(
    DateTimeOffset StartedUtc,
    DateTimeOffset EndedUtc,
    long StartedTimestamp,
    long EndedTimestamp,
    int Width,
    int Height,
    uint Seed,
    double NucleationRate,
    double MinimumVelocity,
    double MaximumVelocity,
    string SourceRevision,
    SimulationWorkerDiagnostics WorkerStart,
    SimulationWorkerDiagnostics WorkerEnd,
    SnapshotMailboxDiagnostics MailboxStart,
    SnapshotMailboxDiagnostics MailboxEnd,
    UiResponsivenessDiagnostics UiStart,
    UiResponsivenessDiagnostics UiEnd)
{
    internal double DurationSeconds => Stopwatch.GetElapsedTime(StartedTimestamp, EndedTimestamp).TotalSeconds;

    internal string ToCsv()
    {
        var rows = new List<string>
        {
            "record_type,metric,value,unit",
            Row("metadata", "schema_version", "1", "version"),
            Row("metadata", "started_utc", StartedUtc.ToString("O", CultureInfo.InvariantCulture), "timestamp"),
            Row("metadata", "ended_utc", EndedUtc.ToString("O", CultureInfo.InvariantCulture), "timestamp"),
            Row("metadata", "duration_seconds", F(DurationSeconds), "s"),
            Row("metadata", "domain", $"{Width}x{Height}", "pixels"),
            Row("metadata", "seed", Seed.ToString(CultureInfo.InvariantCulture), "integer"),
            Row("metadata", "nucleation_rate", F(NucleationRate), "nuclei/pixel^2/s"),
            Row("metadata", "minimum_velocity", F(MinimumVelocity), "px/s"),
            Row("metadata", "maximum_velocity", F(MaximumVelocity), "px/s"),
            Row("metadata", "source_revision", SourceRevision, "commit"),
            Row("metadata", "os", RuntimeInformation.OSDescription, "text"),
            Row("metadata", "architecture", RuntimeInformation.ProcessArchitecture.ToString(), "text"),
            Row("metadata", "logical_processors", Environment.ProcessorCount.ToString(CultureInfo.InvariantCulture), "count"),
            Row("metadata", "cpu_model", Environment.GetEnvironmentVariable("PROCESSOR_IDENTIFIER") ?? "unavailable", "text"),
            Row("metadata", "machine_name", Environment.MachineName, "text"),
            Row("metadata", "dotnet_runtime", RuntimeInformation.FrameworkDescription, "text"),
            Row("metadata", "target_framework", AppContext.TargetFrameworkName ?? "unavailable", "text"),
            Row("metadata", "managed_configuration", BuildConfiguration, "text"),
        };

        double seconds = DurationSeconds;
        AddDelta(rows, "worker_steps", WorkerStart.StepCount, WorkerEnd.StepCount, "steps");
        AddDelta(rows, "worker_iterations", WorkerStart.WorkerIterationCount, WorkerEnd.WorkerIterationCount, "iterations");
        AddDelta(rows, "worker_snapshot_publications", WorkerStart.SnapshotPublicationCount, WorkerEnd.SnapshotPublicationCount, "snapshots");
        AddDelta(rows, "mailbox_accepted_publications", MailboxStart.AcceptedPublicationCount, MailboxEnd.AcceptedPublicationCount, "snapshots");
        AddDelta(rows, "mailbox_replaced_pending", MailboxStart.ReplacedPendingCount, MailboxEnd.ReplacedPendingCount, "snapshots");
        AddDelta(rows, "mailbox_consumed", MailboxStart.ConsumedCount, MailboxEnd.ConsumedCount, "snapshots");
        AddDelta(rows, "mailbox_stale_rejected", MailboxStart.RejectedStaleGenerationCount, MailboxEnd.RejectedStaleGenerationCount, "snapshots");
        AddDelta(rows, "ui_heartbeats", UiStart.HeartbeatCount, UiEnd.HeartbeatCount, "ticks");
        AddDelta(rows, "ui_snapshots_applied", UiStart.SnapshotAppliedCount, UiEnd.SnapshotAppliedCount, "snapshots");

        rows.Add(Row("metric", "worker_steps_per_second",
            F(seconds > 0 ? (WorkerEnd.StepCount - WorkerStart.StepCount) / seconds : 0), "steps/s"));
        rows.Add(Row("metric", "worker_iterations_per_second",
            F(seconds > 0 ? (WorkerEnd.WorkerIterationCount - WorkerStart.WorkerIterationCount) / seconds : 0), "iterations/s"));
        rows.Add(Row("metric", "ui_snapshots_per_second",
            F(seconds > 0 ? (UiEnd.SnapshotAppliedCount - UiStart.SnapshotAppliedCount) / seconds : 0), "snapshots/s"));
        rows.Add(Row("metric", "worker_step_time_total",
            F(WorkerEnd.StepTotalMilliseconds - WorkerStart.StepTotalMilliseconds), "ms"));
        rows.Add(Row("metric", "worker_iteration_time_total",
            F(WorkerEnd.WorkerIterationTotalMilliseconds - WorkerStart.WorkerIterationTotalMilliseconds), "ms"));
        rows.Add(Row("metric", "worker_render_time_total",
            F(WorkerEnd.RenderTotalMilliseconds - WorkerStart.RenderTotalMilliseconds), "ms"));
        rows.Add(Row("metric", "ui_heartbeat_delay_total",
            F(UiEnd.HeartbeatDelayTotalMilliseconds - UiStart.HeartbeatDelayTotalMilliseconds), "ms"));
        rows.Add(Row("metric", "ui_snapshot_application_time_total",
            F(UiEnd.SnapshotApplicationTotalMilliseconds - UiStart.SnapshotApplicationTotalMilliseconds), "ms"));
        rows.Add(Row("metric", "ui_snapshot_age_total",
            F(UiEnd.SnapshotAgeTotalMilliseconds - UiStart.SnapshotAgeTotalMilliseconds), "ms"));
        long heartbeatDelta = UiEnd.HeartbeatCount - UiStart.HeartbeatCount;
        long appliedDelta = UiEnd.SnapshotAppliedCount - UiStart.SnapshotAppliedCount;
        rows.Add(Row("metric", "ui_heartbeat_delay_average",
            F(heartbeatDelta > 0 ? (UiEnd.HeartbeatDelayTotalMilliseconds - UiStart.HeartbeatDelayTotalMilliseconds) / heartbeatDelta : 0), "ms/tick"));
        rows.Add(Row("metric", "ui_snapshot_application_average",
            F(appliedDelta > 0 ? (UiEnd.SnapshotApplicationTotalMilliseconds - UiStart.SnapshotApplicationTotalMilliseconds) / appliedDelta : 0), "ms/snapshot"));
        rows.Add(Row("metric", "ui_snapshot_age_average",
            F(appliedDelta > 0 ? (UiEnd.SnapshotAgeTotalMilliseconds - UiStart.SnapshotAgeTotalMilliseconds) / appliedDelta : 0), "ms"));

        return string.Join("\n", rows) + "\n";
    }

    private static string BuildConfiguration =>
#if DEBUG
        "Debug";
#else
        "Release";
#endif

    private static void AddDelta(List<string> rows, string name, long start, long end, string unit) =>
        rows.Add(Row("metric", name, (end - start).ToString(CultureInfo.InvariantCulture), unit));

    private static string Row(string type, string metric, string value, string unit) =>
        $"{Escape(type)},{Escape(metric)},{Escape(value)},{Escape(unit)}";

    private static string Escape(string value) =>
        "\"" + value.Replace("\"", "\"\"") + "\"";

    private static string F(double value) => value.ToString("G17", CultureInfo.InvariantCulture);
}
