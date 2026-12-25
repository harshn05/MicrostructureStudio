namespace MicrostructureStudio;

/// <summary>
/// Thread-safe, capacity-one hand-off for UI snapshots. A newer snapshot replaces
/// any pending snapshot, and snapshots from retired session generations are rejected.
/// </summary>
internal sealed record SnapshotMailboxDiagnostics(
    long AcceptedPublicationCount,
    long ReplacedPendingCount,
    long ConsumedCount,
    long RejectedStaleGenerationCount);

internal sealed class LatestSimulationSnapshotMailbox
{
    private readonly object _gate = new();
    private SimulationWorkerSnapshot? _latest;
    private long _activeGeneration;
    private long _acceptedPublicationCount;
    private long _replacedPendingCount;
    private long _consumedCount;
    private long _rejectedStaleGenerationCount;

    internal SnapshotMailboxDiagnostics Diagnostics
    {
        get
        {
            lock (_gate)
                return new SnapshotMailboxDiagnostics(
                    _acceptedPublicationCount,
                    _replacedPendingCount,
                    _consumedCount,
                    _rejectedStaleGenerationCount);
        }
    }

    internal void Reset(long activeGeneration)
    {
        lock (_gate)
        {
            _activeGeneration = activeGeneration;
            _latest = null;
        }
    }

    internal bool Publish(SimulationWorkerSnapshot snapshot)
    {
        ArgumentNullException.ThrowIfNull(snapshot);
        lock (_gate)
        {
            if (snapshot.Generation != _activeGeneration)
            {
                _rejectedStaleGenerationCount++;
                return false;
            }

            if (_latest is not null)
                _replacedPendingCount++;

            _latest = snapshot;
            _acceptedPublicationCount++;
            return true;
        }
    }

    internal bool TryTake(out SimulationWorkerSnapshot? snapshot)
    {
        lock (_gate)
        {
            snapshot = _latest;
            _latest = null;
            if (snapshot is not null)
                _consumedCount++;
            return snapshot is not null;
        }
    }

    internal bool HasPending
    {
        get
        {
            lock (_gate)
                return _latest is not null;
        }
    }
}

internal static class SimulationFrameValidator
{
    internal static bool IsValid(
        SimulationWorkerSnapshot snapshot,
        long expectedGeneration,
        int expectedWidth,
        int expectedHeight)
    {
        if (snapshot.Generation != expectedGeneration ||
            snapshot.Width != expectedWidth ||
            snapshot.Height != expectedHeight ||
            expectedWidth <= 0 ||
            expectedHeight <= 0)
            return false;

        try
        {
            int minimumStride = checked(expectedWidth * 4);
            if (snapshot.Stride < minimumStride)
                return false;

            int expectedLength = checked(snapshot.Stride * expectedHeight);
            return snapshot.RgbaFrame.Length == expectedLength;
        }
        catch (OverflowException)
        {
            return false;
        }
    }
}
