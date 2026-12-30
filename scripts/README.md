# Build and Run Scripts

This directory contains Windows command wrappers for configuring, building, publishing, launching the application, and auditing package licensing.

The scripts are convenience entry points. CMake remains responsible for project configuration and native compiler/toolchain detection. The build wrappers select a generator and a dedicated build directory so MSVC and MinGW builds do not share incompatible CMake caches.

## Build and publish

Run the relevant script from the repository root in the matching compiler environment.

| Script | Purpose | Output |
|---|---|---|
| `build-msvc.bat` | Configure and publish a Release build using the MSVC environment | `build_msvc/dotnet_publish/` |
| `build-mingw.bat` | Configure and publish a Release build using the MinGW-w64 environment | `build_mingw/dotnet_publish/` |

Both scripts use CMake with the Ninja generator and invoke the `publish_dotnet` target. The CMake project detects the active C/C++ compiler; the caller must still start the script from an environment in which the intended compiler, CMake, Ninja, and .NET 11 SDK are available on `PATH`.

The two build scripts intentionally use separate build directories. Do not reuse one build directory across MSVC and MinGW because CMake caches the selected generator and compiler.

Example:

```bat
scripts\build-msvc.bat
```

or:

```bat
scripts\build-mingw.bat
```

## Run a published build

| Script | Launches |
|---|---|
| `run-msvc.bat` | `build_msvc/dotnet_publish/MicrostructureStudio.exe` |
| `run-mingw.bat` | `build_mingw/dotnet_publish/MicrostructureStudio.exe` |

Each launcher checks that the expected executable exists before starting it. Build the corresponding configuration first.

## License auditing

| Script | Purpose |
|---|---|
| `audit_licenses.py` | Audits the repository/package license information. |
| `inspect_package_licenses.py` | Inspects package license metadata used by the audit workflow. |

These Python utilities support the project's third-party and package-license review. Run them with a Python interpreter that has the dependencies required by the scripts. Refer to each script's command-line help and source for its current arguments and input expectations.

## Design notes

- Compiler identification is performed by CMake. The build scripts do not manually select a compiler executable.
- The scripts explicitly select Ninja and separate build directories to keep the MSVC and MinGW build trees independent.
- `configure_mingw.bat` was removed because it duplicated the configure-and-publish workflow in `build-mingw.bat`.
- `run.bat` was removed because it was an ambiguous duplicate of `run-mingw.bat`.
- Native build and test details are documented in the repository root and [tests/README.md](../tests/README.md).

This README documents the scripts currently present in this directory. It does not imply that every script or compiler combination has been executed as part of a documentation update.
