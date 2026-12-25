namespace MicrostructureStudio;

internal enum GrainHistogramMetric
{
    Area,
    EquivalentRadius
}

internal enum GrainHistogramBinning
{
    FixedWidth,
    FixedCount
}

internal sealed record GrainHistogramConfiguration
{
    private GrainHistogramConfiguration(GrainHistogramBinning strategy, double binWidth, int binCount)
    {
        Strategy = strategy;
        BinWidth = binWidth;
        BinCount = binCount;
    }

    internal GrainHistogramBinning Strategy { get; }
    internal double BinWidth { get; }
    internal int BinCount { get; }

    internal static GrainHistogramConfiguration FixedWidth(double binWidth)
        => new(GrainHistogramBinning.FixedWidth, binWidth, 0);

    internal static GrainHistogramConfiguration FixedCount(int binCount)
        => new(GrainHistogramBinning.FixedCount, 0.0, binCount);
}

internal sealed record GrainHistogramBin(
    double LowerEdge,
    double UpperEdge,
    ulong GrainCount,
    double NormalizedFrequency,
    double ProbabilityDensity);

internal sealed record GrainSizeHistogram(
    GrainHistogramMetric Metric,
    string Unit,
    GrainHistogramBinning Binning,
    double ConfiguredBinWidth,
    int ConfiguredBinCount,
    ulong PositiveSizeGrainCount,
    ulong ZeroAreaPhantomCount,
    IReadOnlyList<GrainHistogramBin> Bins);

internal sealed record GrainSizeDistributions(
    GrainSizeHistogram Area,
    GrainSizeHistogram EquivalentRadius);

internal static class GrainSizeHistogramCalculator
{
    // Prevent accidental allocations from pathological bin-width configurations.
    internal const int MaximumBinCount = 1_000_000;

    internal static GrainSizeDistributions Calculate(
        IReadOnlyList<ulong> areaPixels,
        GrainHistogramConfiguration areaConfiguration,
        GrainHistogramConfiguration radiusConfiguration)
    {
        ArgumentNullException.ThrowIfNull(areaPixels);
        ArgumentNullException.ThrowIfNull(areaConfiguration);
        ArgumentNullException.ThrowIfNull(radiusConfiguration);

        var areas = new List<double>(areaPixels.Count);
        var radii = new List<double>(areaPixels.Count);
        ulong phantomCount = 0;

        foreach (ulong area in areaPixels)
        {
            if (area == 0)
            {
                phantomCount = checked(phantomCount + 1);
                continue;
            }

            double areaValue = area;
            areas.Add(areaValue);
            radii.Add(Math.Sqrt(areaValue / Math.PI));
        }

        return new GrainSizeDistributions(
            Build(GrainHistogramMetric.Area, "pixel²", areas, phantomCount, areaConfiguration),
            Build(GrainHistogramMetric.EquivalentRadius, "pixels", radii, phantomCount, radiusConfiguration));
    }

    private static GrainSizeHistogram Build(
        GrainHistogramMetric metric,
        string unit,
        List<double> values,
        ulong phantomCount,
        GrainHistogramConfiguration configuration)
    {
        ValidateConfiguration(configuration);

        ulong positiveCount = checked((ulong)values.Count);
        if (values.Count == 0)
        {
            return new GrainSizeHistogram(
                metric, unit, configuration.Strategy,
                configuration.BinWidth, configuration.BinCount,
                0, phantomCount, Array.Empty<GrainHistogramBin>());
        }

        double maximum = values.Max();
        int binCount;
        double width;

        if (configuration.Strategy == GrainHistogramBinning.FixedWidth)
        {
            double ratio = maximum / configuration.BinWidth;
            if (!double.IsFinite(ratio) || ratio > MaximumBinCount)
                throw new ArgumentOutOfRangeException(nameof(configuration),
                    $"The requested fixed width requires more than {MaximumBinCount} bins.");

            binCount = Math.Max(1, checked((int)Math.Ceiling(ratio)));
            width = configuration.BinWidth;

            // Guard against a rounded quotient producing an upper edge below the maximum.
            while (binCount < MaximumBinCount && binCount * width < maximum)
                binCount++;

            if (binCount * width < maximum)
                throw new ArgumentOutOfRangeException(nameof(configuration), "The final histogram edge does not contain the maximum value.");
        }
        else
        {
            binCount = configuration.BinCount;
            width = maximum / binCount;
        }

        if (!double.IsFinite(width) || width <= 0.0)
            throw new ArgumentOutOfRangeException(nameof(configuration), "Computed histogram bin width must be finite and positive.");

        var counts = new ulong[binCount];
        foreach (double value in values)
        {
            double position = value / width;
            if (!double.IsFinite(position))
                throw new ArgumentOutOfRangeException(nameof(configuration), "A histogram bin position is not finite.");

            int index;
            if (value == maximum)
            {
                index = binCount - 1;
            }
            else
            {
                double floored = Math.Floor(position);
                if (floored < 0.0 || floored >= binCount)
                    throw new InvalidOperationException("A positive grain size fell outside the computed histogram range.");
                index = (int)floored;
            }

            counts[index] = checked(counts[index] + 1);
        }

        var bins = new GrainHistogramBin[binCount];
        ulong verifiedCount = 0;
        for (int i = 0; i < binCount; i++)
        {
            double lower = i * width;
            double upper = (i + 1) * width;
            if (!double.IsFinite(lower) || !double.IsFinite(upper) || upper <= lower)
                throw new ArgumentOutOfRangeException(nameof(configuration), "Histogram edges are non-finite or not strictly increasing.");

            verifiedCount = checked(verifiedCount + counts[i]);
            double frequency = (double)counts[i] / positiveCount;
            bins[i] = new GrainHistogramBin(
                lower,
                upper,
                counts[i],
                frequency,
                frequency / width);
        }

        if (verifiedCount != positiveCount)
            throw new InvalidOperationException("Histogram count conservation failed.");

        return new GrainSizeHistogram(
            metric, unit, configuration.Strategy,
            configuration.BinWidth, configuration.BinCount,
            positiveCount, phantomCount, Array.AsReadOnly(bins));
    }

    private static void ValidateConfiguration(GrainHistogramConfiguration configuration)
    {
        switch (configuration.Strategy)
        {
            case GrainHistogramBinning.FixedWidth:
                if (!double.IsFinite(configuration.BinWidth) || configuration.BinWidth <= 0.0)
                    throw new ArgumentOutOfRangeException(nameof(configuration), "Fixed bin width must be finite and positive.");
                break;

            case GrainHistogramBinning.FixedCount:
                if (configuration.BinCount <= 0 || configuration.BinCount > MaximumBinCount)
                    throw new ArgumentOutOfRangeException(nameof(configuration),
                        $"Fixed bin count must be between 1 and {MaximumBinCount}.");
                break;

            default:
                throw new ArgumentOutOfRangeException(nameof(configuration), "Unknown histogram binning strategy.");
        }
    }
}
