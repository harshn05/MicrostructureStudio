namespace MicrostructureStudio;

internal static class GrainStatisticsTests
{
    internal static int Run()
    {
        int failures = 0;

        ulong[] retrieved = GrainStatisticsService.ReadPixelAreas((destination, capacity) =>
        {
            if (destination is null) return 3;
            if (capacity != 3) return 0;
            destination[0] = 12;
            destination[1] = 0;
            destination[2] = 7;
            return 3;
        });
        Check("grain areas: two-call bulk retrieval", retrieved.SequenceEqual(new ulong[] { 12, 0, 7 }));

        // Exercise the real C ABI through P/Invoke. The test runner must have
        // the CMake native_bin directory on PATH.
        try
        {
            using SimulationSafeHandle? simulation = NativeMethods.Create(512, 512, 12345);
            if (simulation is null)
                Check("grain areas: real native simulation creation", false);
            else
            {
                NativeMethods.SetParameters(simulation, 0.001, 10.0, 10.0);
                NativeMethods.Step(simulation, 0.25);
                int nucleusCount = NativeMethods.GetNucleusCount(simulation);
                ulong[] nativeAreas = GrainStatisticsService.ReadPixelAreas(simulation);
                Check("grain areas: real native P/Invoke returns grains", nucleusCount > 0);
                Check("grain areas: P/Invoke array length matches nucleus count", nativeAreas.Length == nucleusCount);
                Check("grain areas: P/Invoke returns populated ownership counts", nativeAreas.Any(area => area > 0));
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
        catch (InvalidOperationException) { mismatchRejected = true; }
        Check("grain areas: changing grain count rejected", mismatchRejected);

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
            NearlyEqual(stats.Population.PopulationStandardDeviationAreaPixels!.Value, Math.Sqrt(1.25)));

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
            NearlyEqual(partial.Grains.Sum(g => g.DomainAreaFraction), partial.CurrentOwnedDomainFraction));
        Check("derived grain metrics: owned shares sum to one",
            NearlyEqual(partial.Grains.Sum(g => g.OwnedAreaShare ?? 0.0), 1.0));
        Check("derived grain metrics: equivalent-radius population summaries are defined",
            stats.Population.MeanEquivalentRadiusPixels.HasValue &&
            stats.Population.MedianEquivalentRadiusPixels.HasValue &&
            stats.Population.PopulationStandardDeviationEquivalentRadiusPixels.HasValue);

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

        var fixedWidth = GrainSizeHistogramCalculator.Calculate(
            new ulong[] { 2, 4, 6, 0 },
            GrainHistogramConfiguration.FixedWidth(2.0),
            GrainHistogramConfiguration.FixedWidth(0.8));
        Check("grain histograms: fixed-width exact interior edges and final maximum",
            fixedWidth.Area.Bins.Count == 3 &&
            fixedWidth.Area.Bins[0].GrainCount == 0 &&
            fixedWidth.Area.Bins[1].GrainCount == 1 &&
            fixedWidth.Area.Bins[2].GrainCount == 2 &&
            fixedWidth.Area.Bins[2].LowerEdge == 4.0 &&
            fixedWidth.Area.Bins[2].UpperEdge == 6.0);
        Check("grain histograms: phantom grains excluded but reported",
            fixedWidth.Area.PositiveSizeGrainCount == 3 &&
            fixedWidth.Area.ZeroAreaPhantomCount == 1 &&
            fixedWidth.Area.Bins.Aggregate(0UL, (total, bin) => checked(total + bin.GrainCount)) == 3UL);

        var extended = GrainSizeHistogramCalculator.Calculate(
            new ulong[] { 1, 5 },
            GrainHistogramConfiguration.FixedWidth(2.0),
            GrainHistogramConfiguration.FixedCount(2));
        Check("grain histograms: fixed-width final bin extends beyond maximum",
            extended.Area.Bins.Count == 3 &&
            extended.Area.Bins[^1].LowerEdge == 4.0 &&
            extended.Area.Bins[^1].UpperEdge == 6.0 &&
            extended.Area.Bins[^1].GrainCount == 1);

        var fixedCount = GrainSizeHistogramCalculator.Calculate(
            new ulong[] { 2, 4, 6, 0 },
            GrainHistogramConfiguration.FixedCount(3),
            GrainHistogramConfiguration.FixedCount(3));
        Check("grain histograms: fixed-count edge assignment and maximum inclusion",
            fixedCount.Area.Bins.Count == 3 &&
            fixedCount.Area.Bins.Select(b => b.GrainCount).SequenceEqual(new ulong[] { 0, 1, 2 }));

        var constant = GrainSizeHistogramCalculator.Calculate(
            new ulong[] { 7, 7, 7 },
            GrainHistogramConfiguration.FixedCount(4),
            GrainHistogramConfiguration.FixedCount(2));
        Check("grain histograms: constant population included in final bin",
            constant.Area.Bins.Count == 4 &&
            constant.Area.Bins[^1].GrainCount == 3);

        Check("grain histograms: normalized frequency sums to one",
            NearlyEqual(fixedWidth.Area.Bins.Sum(b => b.NormalizedFrequency), 1.0));
        Check("grain histograms: probability density integrates to one",
            NearlyEqual(fixedWidth.Area.Bins.Sum(b =>
                b.ProbabilityDensity * (b.UpperEdge - b.LowerEdge)), 1.0));
        Check("grain histograms: area and radius use independent units",
            fixedWidth.Area.Unit == "pixel²" &&
            fixedWidth.EquivalentRadius.Unit == "pixels" &&
            fixedWidth.Area.Bins.Count != fixedWidth.EquivalentRadius.Bins.Count);

        var allPhantomHistograms = GrainSizeHistogramCalculator.Calculate(
            new ulong[] { 0, 0 },
            GrainHistogramConfiguration.FixedWidth(1.0),
            GrainHistogramConfiguration.FixedCount(5));
        Check("grain histograms: all-phantom population returns empty histograms",
            allPhantomHistograms.Area.Bins.Count == 0 &&
            allPhantomHistograms.EquivalentRadius.Bins.Count == 0 &&
            allPhantomHistograms.Area.PositiveSizeGrainCount == 0 &&
            allPhantomHistograms.Area.ZeroAreaPhantomCount == 2);

        var noGrainsHistograms = GrainSizeHistogramCalculator.Calculate(
            Array.Empty<ulong>(),
            GrainHistogramConfiguration.FixedWidth(1.0),
            GrainHistogramConfiguration.FixedCount(5));
        Check("grain histograms: empty population returns empty histograms",
            noGrainsHistograms.Area.Bins.Count == 0 &&
            noGrainsHistograms.Area.ZeroAreaPhantomCount == 0);

        CheckThrows<ArgumentOutOfRangeException>("grain histograms: zero fixed width rejected",
            () => GrainSizeHistogramCalculator.Calculate(new ulong[] { 1 },
                GrainHistogramConfiguration.FixedWidth(0.0), GrainHistogramConfiguration.FixedCount(2)));
        CheckThrows<ArgumentOutOfRangeException>("grain histograms: non-finite fixed width rejected",
            () => GrainSizeHistogramCalculator.Calculate(new ulong[] { 1 },
                GrainHistogramConfiguration.FixedWidth(double.NaN), GrainHistogramConfiguration.FixedCount(2)));
        CheckThrows<ArgumentOutOfRangeException>("grain histograms: zero fixed count rejected",
            () => GrainSizeHistogramCalculator.Calculate(new ulong[] { 1 },
                GrainHistogramConfiguration.FixedCount(0), GrainHistogramConfiguration.FixedCount(2)));
        CheckThrows<ArgumentOutOfRangeException>("grain histograms: excessive fixed count rejected",
            () => GrainSizeHistogramCalculator.Calculate(new ulong[] { 1 },
                GrainHistogramConfiguration.FixedCount(GrainSizeHistogramCalculator.MaximumBinCount + 1),
                GrainHistogramConfiguration.FixedCount(2)));
        CheckThrows<ArgumentOutOfRangeException>("grain histograms: pathological fixed width rejected",
            () => GrainSizeHistogramCalculator.Calculate(new ulong[] { 1, 2 },
                GrainHistogramConfiguration.FixedWidth(1e-12), GrainHistogramConfiguration.FixedCount(2)));

        return failures;

        void Check(string name, bool passed)
        {
            if (passed) Console.WriteLine($"PASS: {name}");
            else { failures++; Console.Error.WriteLine($"FAIL: {name}"); }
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
