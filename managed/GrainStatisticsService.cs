namespace MicrostructureStudio;

internal static class GrainStatisticsService
{
    internal static ulong[] ReadPixelAreas(SimulationSafeHandle simulation)
    {
        ArgumentNullException.ThrowIfNull(simulation);
        return ReadPixelAreas((destination, capacity) =>
            NativeMethods.GetGrainAreaPixels(simulation, destination, capacity));
    }

    // Kept as a small delegate-driven boundary so sizing and consistency
    // behaviour can be tested without loading the native DLL.
    internal static ulong[] ReadPixelAreas(Func<ulong[]?, int, ulong> query)
    {
        ArgumentNullException.ThrowIfNull(query);

        ulong required = query(null, 0);
        if (required > int.MaxValue)
            throw new InvalidOperationException("Native grain count exceeds the managed array limit.");

        var areas = new ulong[(int)required];
        ulong written = query(areas, areas.Length);
        if (written != required)
            throw new InvalidOperationException(
                "The grain count changed while statistics were being read.");

        return areas;
    }
}
