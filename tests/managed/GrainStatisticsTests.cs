namespace MicrostructureStudio;

internal static class GrainStatisticsTests
{
    internal static int Run()
    {
        int failures = 0;

        ulong[] areas = GrainStatisticsService.ReadPixelAreas((destination, capacity) =>
        {
            if (destination is null)
                return 3;
            if (capacity != 3)
                return 0;
            destination[0] = 12;
            destination[1] = 0;
            destination[2] = 7;
            return 3;
        });
        Check("grain areas: two-call bulk retrieval", areas.SequenceEqual(new ulong[] { 12, 0, 7 }));

        // Exercise the real C ABI through P/Invoke. The test runner must
        // have MicrostructureCore.dll on PATH (native_bin from the CMake build).
        try
        {
            using SimulationSafeHandle? simulation = NativeMethods.Create(512, 512, 12345);
            if (simulation is null)
            {
                Check("grain areas: real native simulation creation", false);
            }
            else
            {
                NativeMethods.SetParameters(simulation, 0.001, 10.0, 10.0);
                NativeMethods.Step(simulation, 0.25);

                int nucleusCount = NativeMethods.GetNucleusCount(simulation);
                ulong[] nativeAreas = GrainStatisticsService.ReadPixelAreas(simulation);
                Check("grain areas: real native P/Invoke returns grains", nucleusCount > 0);
                Check("grain areas: P/Invoke array length matches nucleus count",
                    nativeAreas.Length == nucleusCount);
                Check("grain areas: P/Invoke returns populated ownership counts",
                    nativeAreas.Any(area => area > 0));
            }
        }
        catch (DllNotFoundException)
        {
            Check("grain areas: real native DLL available on PATH", false);
        }
        catch (EntryPointNotFoundException)
        {
            Check("grain areas: native grain-area export available", false);
        }

        bool mismatchRejected = false;
        int calls = 0;
        try
        {
            _ = GrainStatisticsService.ReadPixelAreas((destination, capacity) =>
            {
                calls++;
                return calls == 1 ? 2UL : 3UL;
            });
        }
        catch (InvalidOperationException)
        {
            mismatchRejected = true;
        }
        Check("grain areas: changing grain count rejected", mismatchRejected);

        return failures;

        void Check(string name, bool passed)
        {
            if (passed)
                Console.WriteLine($"PASS: {name}");
            else
            {
                failures++;
                Console.Error.WriteLine($"FAIL: {name}");
            }
        }
    }
}
