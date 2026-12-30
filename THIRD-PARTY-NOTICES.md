# Third-Party Notices

MicrostructureStudio includes and redistributes third-party software. This document is an attribution and release-packaging index for the Windows x64 self-contained release.

**Important:** This index does not replace the original licence texts or upstream third-party notices. Include the original notice files identified below in every binary distribution. Package versions and the .NET runtime must be re-audited whenever dependencies or the publishing SDK/runtime changes.

## Application dependencies

Versions below are from the dependency list supplied for this release using `dotnet list managed/MicrostructureStudio.csproj package --include-transitive`.

| Package | Version | Licence / notice |
|---|---:|---|
| Avalonia | 12.2.0 | MIT |
| Avalonia.Desktop | 12.2.0 | MIT |
| Avalonia.Themes.Fluent | 12.2.0 | MIT |
| Avalonia.FreeDesktop | 12.2.0 | MIT |
| Avalonia.FreeDesktop.AtSpi | 12.2.0 | MIT |
| Avalonia.HarfBuzz | 12.2.0 | MIT |
| Avalonia.Native | 12.2.0 | MIT |
| Avalonia.Remote.Protocol | 12.2.0 | MIT |
| Avalonia.Skia | 12.2.0 | MIT |
| Avalonia.Win32 | 12.2.0 | MIT |
| Avalonia.X11 | 12.2.0 | MIT |
| Avalonia.BuildServices | 12.0.0 | Verify exact package metadata; retain its licence material |
| Avalonia.Angle.Windows.Natives | 2.1.27548.20260419 | BSD-style; retain package `LICENSE` |
| HarfBuzzSharp | 8.3.1.3 | MIT |
| HarfBuzzSharp.NativeAssets.Win32 | 8.3.1.3 | MIT plus bundled third-party notices |
| SkiaSharp | 3.119.4 | MIT |
| SkiaSharp.NativeAssets.Win32 | 3.119.4 | MIT plus bundled third-party notices |
| MicroCom.Runtime | 0.11.7 | MIT |
| Tmds.DBus.Protocol | 0.94.1 | MIT |
| Microsoft.NET.ILLink.Tasks | 11.0.0 | Microsoft package; retain its package licence/notice material |

The package licence identifiers do not mean that every bundled native component is separately MIT-licensed.

## Required upstream notice material

### Avalonia

Avalonia is distributed under the MIT licence. Preserve its upstream copyright and permission notice.

- Project: https://github.com/AvaloniaUI/Avalonia
- Licence for the pinned release: https://github.com/AvaloniaUI/Avalonia/blob/12.2.0/licence.md

### SkiaSharp and HarfBuzzSharp

The NuGet cache inspection for SkiaSharp 3.119.4 and HarfBuzzSharp 8.3.1.3 found `LICENSE.txt` and `THIRD-PARTY-NOTICES.txt` in the Windows native-assets packages.

**Redistribution instruction:** copy the original files from the exact restored NuGet packages into the release archive. Do not replace the upstream third-party notice file with this summary.

The inspected notice material identifies third-party components including ANGLE, HarfBuzz, Skia and other bundled projects. It contains multiple copyright notices and licence texts, including MIT/Old MIT, BSD-style, Apache 2.0 and other terms. The complete notice file supplied with the pinned package is authoritative for that package version.

- SkiaSharp 3.119.4: https://www.nuget.org/packages/SkiaSharp/3.119.4
- HarfBuzzSharp 8.3.1.3: https://www.nuget.org/packages/HarfBuzzSharp/8.3.1.3
- SkiaSharp source/licence: https://github.com/dotnet/SkiaSharp/tree/v3.119.4
- HarfBuzz source/licence: https://github.com/harfbuzz/harfbuzz/blob/main/COPYING

### ANGLE

The inspected `Avalonia.Angle.Windows.Natives` package contains a `LICENSE` file with BSD-style redistribution terms. Preserve that file verbatim.

The SkiaSharp/HarfBuzzSharp third-party notice also contains an ANGLE notice. Retain the package-provided notice material where applicable.

### MicroCom.Runtime and Tmds.DBus.Protocol

The reported package graph includes MicroCom.Runtime 0.11.7 and Tmds.DBus.Protocol 0.94.1. Preserve the licence and notice files distributed in those exact NuGet packages. Do not infer terms from a different package version.

## .NET 11 self-contained Windows deployment

The managed application is published as a self-contained, single-file Windows x64 executable. The .NET runtime is bundled into `MicrostructureStudio.exe`, even though it does not appear as a separate DLL in the publish directory.

Microsoft distinguishes .NET source/package licensing from product-distribution licensing. Windows .NET product distributions are subject to the .NET Library License. The distribution also includes third-party components with their own notices.

For the exact .NET 11 runtime used by the release:

1. Identify the runtime version actually used by the publish output and SDK.
2. Obtain the matching Windows runtime licensing material and third-party notices from the corresponding official .NET distribution/runtime pack.
3. Include the applicable .NET Library License and matching runtime third-party notices in the release archive.
4. Do not assume that a notice file from the current `main` branch is version-matched to the runtime bundled in this release.

Official Microsoft references:

- .NET licensing overview: https://github.com/dotnet/core/blob/main/license-information.md
- Windows .NET Library License: https://dotnet.microsoft.com/dotnet_library_license.htm
- .NET runtime third-party notices: https://github.com/dotnet/runtime/blob/main/THIRD-PARTY-NOTICES.TXT
- .NET runtime licence: https://github.com/dotnet/runtime/blob/main/LICENSE.TXT

## Suggested release archive layout

```text
MicrostructureStudio/
├── MicrostructureStudio.exe
├── MicrostructureCore.dll
├── LICENSE
└── THIRD-PARTY-NOTICES/
    ├── THIRD-PARTY-NOTICES.md
    ├── Avalonia-LICENSE.md
    ├── SkiaSharp-LICENSE.txt
    ├── SkiaSharp-THIRD-PARTY-NOTICES.txt
    ├── HarfBuzzSharp-LICENSE.txt
    ├── HarfBuzzSharp-THIRD-PARTY-NOTICES.txt
    ├── Avalonia-Angle-LICENSE
    └── dotnet/
        ├── LICENSE.TXT
        ├── THIRD-PARTY-NOTICES.TXT
        └── DOTNET-LIBRARY-LICENSE.txt
```

Use the exact filenames and contents supplied by the corresponding package/runtime. The names above are a suggested archive layout, not a claim that every listed file has already been collected.

## Audit status and limitations

- The package list above is based on the dependency output supplied for this release.
- The NuGet cache inspection confirmed the SkiaSharp/HarfBuzzSharp licence and notice files listed above, and an ANGLE `LICENSE` file.
- The publish directory contained only `MicrostructureStudio.exe` and `MicrostructureCore.dll`. This confirms that managed dependencies are bundled into the single-file executable; it does not independently prove which native components are loaded at runtime.
- A notice file may mention components not used by this application's particular execution path. Preserve the complete upstream notice file rather than deleting entries without a package/binary-level audit.
- FreeType-related licensing text appears in the inspected bundled notices. Its presence alone does not establish that the application is subject to the GPL. Retain the original notice and verify the precise component/licence mapping against the exact package version before making a legal conclusion.
- This document is a technical attribution aid, not legal advice or a formal legal opinion. Final redistribution review should be performed against the exact release binaries and package/runtime versions.

## Re-audit checklist for every release

- [ ] Record the exact output of `dotnet list managed/MicrostructureStudio.csproj package --include-transitive`.
- [ ] Record the exact .NET SDK and runtime versions used for publishing.
- [ ] Collect licence and notice files from the exact restored NuGet package versions.
- [ ] Collect matching Windows .NET runtime licence and third-party notice files.
- [ ] Confirm the final ZIP contains all required original notices.
- [ ] Review changes whenever a package, runtime, RID or publish configuration changes.
