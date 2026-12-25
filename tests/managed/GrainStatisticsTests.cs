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
