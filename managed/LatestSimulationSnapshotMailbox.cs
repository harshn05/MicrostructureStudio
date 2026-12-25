namespace MicrostructureStudio;

/// <summary>
/// Thread-safe, capacity-one hand-off for UI snapshots. A newer snapshot replaces
/// any pending snapshot, and snapshots from retired session generations are rejected.
/// </summary>
internal sealed class LatestSimulationSnapshotMailbox
{
    private readonly object _gate = new();
    private SimulationWorkerSnapshot? _latest;
    private long _activeGeneration;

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
                return false;

            _latest = snapshot;
            return true;
        }
    }

    internal bool TryTake(out SimulationWorkerSnapshot? snapshot)
    {
        lock (_gate)
        {
            snapshot = _latest;
            _latest = null;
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
