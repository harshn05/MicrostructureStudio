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

namespace MicrostructureStudio;

internal static class GrainStatisticsTests
{
    internal static int Run()
    {
        int failures = 0;

        var empty = GrainStatisticsCalculator.Calculate(10, 10, Array.Empty<ulong>(), 0.0);
        Check("derived grain metrics: empty population has null summaries",
            empty.Population.GrainCount == 0 &&
            empty.Population.MeanAreaPixels is null &&
            empty.Population.MedianAreaPixels is null &&
            empty.Population.PopulationStandardDeviationAreaPixels is null &&
            empty.Population.MeanEquivalentRadiusPixels is null &&
            empty.Population.MedianEquivalentRadiusPixels is null &&
            empty.Population.PopulationStandardDeviationEquivalentRadiusPixels is null);

        var full = GrainStatisticsCalculator.Calculate(4, 3, new ulong[] { 12 }, 0.4);
        Check("derived grain metrics: single grain fills domain",
            full.Grains[0].AreaPixels == 12 &&
            NearlyEqual(full.Grains[0].DomainAreaFraction, 1.0) &&
            NearlyEqual(full.Grains[0].OwnedAreaShare!.Value, 1.0) &&
            NearlyEqual(full.CurrentOwnedDomainFraction, 1.0) &&
            NearlyEqual(full.Grains[0].EquivalentRadiusPixels, Math.Sqrt(12.0 / Math.PI)));

        var partial = GrainStatisticsCalculator.Calculate(10, 10, new ulong[] { 10, 20, 0 }, 0.75);
        Check("derived grain metrics: domain fraction differs from owned share",
            NearlyEqual(partial.Grains[0].DomainAreaFraction, 0.1) &&
            NearlyEqual(partial.Grains[0].OwnedAreaShare!.Value, 1.0 / 3.0) &&
            NearlyEqual(partial.Grains[1].DomainAreaFraction, 0.2) &&
            NearlyEqual(partial.Grains[1].OwnedAreaShare!.Value, 2.0 / 3.0) &&
            partial.Grains[2].AreaPixels == 0 &&
            partial.Grains[2].OwnedAreaShare == 0.0);

        Check("derived grain metrics: current owned fraction separate from historical coverage",
            NearlyEqual(partial.CurrentOwnedDomainFraction, 0.3) &&
            NearlyEqual(partial.HistoricalTransformedCoverage, 0.75));

        var stats = GrainStatisticsCalculator.Calculate(10, 10, new ulong[] { 1, 2, 3, 4 }, 0.1);
        Check("derived grain metrics: even median",
            NearlyEqual(stats.Population.MedianAreaPixels!.Value, 2.5));
        Check("derived grain metrics: mean and population standard deviation",
            NearlyEqual(stats.Population.MeanAreaPixels!.Value, 2.5) &&
            NearlyEqual(stats.Population.PopulationStandardDeviationAreaPixels!.Value,
                Math.Sqrt(1.25)));

        var odd = GrainStatisticsCalculator.Calculate(10, 10, new ulong[] { 9, 1, 5 }, 0.0);
        Check("derived grain metrics: odd median", NearlyEqual(odd.Population.MedianAreaPixels!.Value, 5.0));

        var phantom = GrainStatisticsCalculator.Calculate(10, 10, new ulong[] { 0, 0, 0 }, 0.0);
        Check("derived grain metrics: all phantom grains retained",
            phantom.Grains.Count == 3 &&
            phantom.Grains.All(g => g.AreaPixels == 0 && g.EquivalentRadiusPixels == 0.0) &&
            phantom.Grains.All(g => g.OwnedAreaShare is null) &&
            phantom.Population.MeanAreaPixels == 0.0 &&
            phantom.Population.PopulationStandardDeviationAreaPixels == 0.0);

        Check("derived grain metrics: domain fractions sum to current owned fraction",
            NearlyEqual(partial.Grains.Sum(g => g.DomainAreaFraction),
                partial.CurrentOwnedDomainFraction));
        Check("derived grain metrics: owned shares sum to one",
            NearlyEqual(partial.Grains.Sum(g => g.OwnedAreaShare ?? 0.0), 1.0));

        CheckThrows<ArgumentOutOfRangeException>("derived grain metrics: zero width rejected",
            () => GrainStatisticsCalculator.Calculate(0, 10, Array.Empty<ulong>(), 0.0));
        CheckThrows<ArgumentOutOfRangeException>("derived grain metrics: negative height rejected",
            () => GrainStatisticsCalculator.Calculate(10, -1, Array.Empty<ulong>(), 0.0));
        CheckThrows<ArgumentException>("derived grain metrics: area sum beyond domain rejected",
            () => GrainStatisticsCalculator.Calculate(2, 2, new ulong[] { 3, 2 }, 0.0));
        CheckThrows<ArgumentException>("derived grain metrics: area sum overflow rejected",
            () => GrainStatisticsCalculator.Calculate(int.MaxValue, int.MaxValue,
                new ulong[] { ulong.MaxValue, 1 }, 0.0));
        CheckThrows<ArgumentOutOfRangeException>("derived grain metrics: invalid historical coverage rejected",
            () => GrainStatisticsCalculator.Calculate(10, 10, Array.Empty<ulong>(), double.NaN));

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

        void CheckThrows<TException>(string name, Action action) where TException : Exception
        {
            bool threw = false;
            try { action(); }
            catch (TException) { threw = true; }
            Check(name, threw);
        }
    }

    private static bool NearlyEqual(double actual, double expected, double tolerance = 1e-12)
        => Math.Abs(actual - expected) <= tolerance;
}
