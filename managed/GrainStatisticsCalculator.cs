namespace MicrostructureStudio;

internal sealed record GrainMetric(
    int GrainId,
    ulong AreaPixels,
    double DomainAreaFraction,
    double? OwnedAreaShare,
    double EquivalentRadiusPixels);

internal sealed record GrainPopulationSummary(
    int GrainCount,
    double? MeanAreaPixels,
    double? MedianAreaPixels,
    double? PopulationStandardDeviationAreaPixels,
    double? MeanEquivalentRadiusPixels,
    double? MedianEquivalentRadiusPixels,
    double? PopulationStandardDeviationEquivalentRadiusPixels);

internal sealed record GrainStatisticsSnapshot(
    IReadOnlyList<GrainMetric> Grains,
    GrainPopulationSummary Population,
    double CurrentOwnedDomainFraction,
    double HistoricalTransformedCoverage);

internal static class GrainStatisticsCalculator
{
    internal static GrainStatisticsSnapshot Calculate(
        int width,
        int height,
        IReadOnlyList<ulong> areaPixels,
        double historicalTransformedCoverage)
    {
        ArgumentNullException.ThrowIfNull(areaPixels);

        if (width <= 0)
            throw new ArgumentOutOfRangeException(nameof(width), "Domain width must be positive.");
        if (height <= 0)
            throw new ArgumentOutOfRangeException(nameof(height), "Domain height must be positive.");
        if (!double.IsFinite(historicalTransformedCoverage) ||
            historicalTransformedCoverage < 0.0 ||
            historicalTransformedCoverage > 1.0)
            throw new ArgumentOutOfRangeException(nameof(historicalTransformedCoverage),
                "Historical transformed coverage must be finite and within [0, 1].");

        ulong domainPixels;
        try
        {
            domainPixels = checked((ulong)width * (ulong)height);
        }
        catch (OverflowException ex)
        {
            throw new ArgumentOutOfRangeException(nameof(width), "Domain pixel count overflowed.", ex);
        }

        ulong ownedPixels = 0;
        foreach (ulong area in areaPixels)
        {
            try
            {
                ownedPixels = checked(ownedPixels + area);
            }
            catch (OverflowException ex)
            {
                throw new ArgumentException("The sum of grain areas overflowed.", nameof(areaPixels), ex);
            }

            if (ownedPixels > domainPixels)
                throw new ArgumentException(
                    "The sum of grain areas cannot exceed the number of domain pixels.",
                    nameof(areaPixels));
        }

        int count = areaPixels.Count;
        var metrics = new GrainMetric[count];
        var areas = new double[count];
        var radii = new double[count];

        for (int i = 0; i < count; i++)
        {
            ulong area = areaPixels[i];
            double areaAsDouble = (double)area;
            double radius = Math.Sqrt(areaAsDouble / Math.PI);

            areas[i] = areaAsDouble;
            radii[i] = radius;
            metrics[i] = new GrainMetric(
                i,
                area,
                areaAsDouble / domainPixels,
                ownedPixels == 0 ? null : areaAsDouble / ownedPixels,
                radius);
        }

        double currentOwnedDomainFraction = (double)ownedPixels / domainPixels;
        var population = new GrainPopulationSummary(
            count,
            Mean(areas),
            Median(areas),
            PopulationStandardDeviation(areas),
            Mean(radii),
            Median(radii),
            PopulationStandardDeviation(radii));

        return new GrainStatisticsSnapshot(
            Array.AsReadOnly(metrics),
            population,
            currentOwnedDomainFraction,
            historicalTransformedCoverage);
    }

    private static double? Mean(double[] values)
    {
        if (values.Length == 0)
            return null;

        // Incremental mean avoids summing large values before division.
        double mean = 0.0;
        for (int i = 0; i < values.Length; i++)
            mean += (values[i] - mean) / (i + 1);
        return mean;
    }

    private static double? Median(double[] values)
    {
        if (values.Length == 0)
            return null;

        double[] sorted = (double[])values.Clone();
        Array.Sort(sorted);
        int middle = sorted.Length / 2;
        if ((sorted.Length & 1) != 0)
            return sorted[middle];

        // Halve before addition to reduce overflow risk.
        return sorted[middle - 1] / 2.0 + sorted[middle] / 2.0;
    }

    private static double? PopulationStandardDeviation(double[] values)
    {
        if (values.Length == 0)
            return null;

        double mean = Mean(values)!.Value;
        double sumSquaredDeviations = 0.0;
        foreach (double value in values)
        {
            double deviation = value - mean;
            sumSquaredDeviations += deviation * deviation;
        }

        return Math.Sqrt(sumSquaredDeviations / values.Length);
    }
}
