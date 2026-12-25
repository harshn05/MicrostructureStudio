using System.Runtime.InteropServices;

namespace MicrostructureStudio;

internal static class NativeMethods
{
    private const string Dll = "MicrostructureCore.dll";

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl, EntryPoint = "ms_create")]
    private static extern IntPtr CreateNative(int w, int h, uint seed);

    internal static SimulationSafeHandle? Create(int width, int height, uint seed)
    {
        IntPtr handle = CreateNative(width, height, seed);
        return handle == IntPtr.Zero ? null : new SimulationSafeHandle(handle);
    }

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl, EntryPoint = "ms_destroy")]
    internal static extern void DestroyNative(IntPtr simulation);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl, EntryPoint = "ms_reset")]
    internal static extern void Reset(SimulationSafeHandle simulation, uint seed);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl, EntryPoint = "ms_set_parameters")]
    internal static extern void SetParameters(SimulationSafeHandle simulation, double rate, double min, double max);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl, EntryPoint = "ms_step")]
    internal static extern void Step(SimulationSafeHandle simulation, double dt);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl, EntryPoint = "ms_render_rgba")]
    internal static extern void RenderRgba(SimulationSafeHandle simulation, IntPtr dst, int stride);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl, EntryPoint = "ms_get_nucleus_count")]
    internal static extern int GetNucleusCount(SimulationSafeHandle simulation);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl, EntryPoint = "ms_get_simulation_time")]
    internal static extern double GetSimulationTime(SimulationSafeHandle simulation);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl, EntryPoint = "ms_get_coverage")]
    internal static extern double GetCoverage(SimulationSafeHandle simulation);

    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl, EntryPoint = "ms_get_grain_area_pixels")]
    internal static extern ulong GetGrainAreaPixels(SimulationSafeHandle simulation, [Out] ulong[]? destination, int capacity);
}
