using Microsoft.Win32.SafeHandles;

namespace MicrostructureStudio;

/// <summary>
/// Owns one native MicrostructureCore simulation handle.
/// SafeHandle guarantees that the native handle is released exactly once,
/// including when managed code exits through an exception path.
/// </summary>
internal sealed class SimulationSafeHandle : SafeHandleZeroOrMinusOneIsInvalid
{
    internal SimulationSafeHandle(IntPtr handle)
        : base(ownsHandle: true)
    {
        SetHandle(handle);
    }

    protected override bool ReleaseHandle()
    {
        NativeMethods.DestroyNative(handle);
        return true;
    }
}
