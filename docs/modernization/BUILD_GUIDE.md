# Build guide

## Verified host

Windows 11 host; Git; Visual Studio Build Tools 2026 (MSBuild 18.10.1, MSVC 14.51 / v145); Windows SDK 10.0.26100.0; Python 3.14.7; .NET SDK present. This is a host-specific baseline, not the repository's declared toolchain. Projects declare older toolsets, use command-line override. CMake was not installed on PATH at audit.

Legacy D3DX headers were installed user-locally from NuGet package `Microsoft.DXSDK.D3DX` 9.29.952.8 at `%LOCALAPPDATA%\AntiquatedEngine\DXSDK-9.29.952.8\Include`; `DXSDK_DIR` was set as a user environment variable. Legacy includes also expect a sibling path named `Antiquated`; a junction was created outside the repository pointing to this checkout. Do not commit either environment change.

## Build and test command (PowerShell)

```powershell
powershell -ExecutionPolicy Bypass -File .\BuildAndTestWindows.ps1 -PlatformToolset v145
```

The script discovers MSBuild from `PATH` or Visual Studio's `vswhere`, builds libraries, tools and the `Debug DX9` Win32 samples in dependency order, then runs UIX, HTTP TLS and MaxATM exporter tests. Pass `-MSBuildPath` when discovery is unavailable, `-PlatformToolset` when project defaults do not match the installed compiler, or `-DXSDKDir` to select the legacy D3DX SDK. It detects the documented per-user SDK directory when present. `-SkipSamples` permits library/tool/test work on hosts without D3DX; it does not count as a full sample build. `-BuildOnly` omits tests. Set the sample app working directory to `Exe` when launching manually.

If using VS2022/MSVC v143, verify every project (notably `LinearMath`, which says `v120_xp`) in that environment before omitting the toolset override. Samples have no plain Debug solution configuration: the script uses `Debug DX9`.

## Tests / tools

UIX suite can also run independently with `powershell -ExecutionPolicy Bypass -File Tests\UIXTests\RunUIXTests.ps1 -PlatformToolset v145`. The runner discovers MSBuild through `vswhere` or `PATH`; `-MSBuildPath` and `-PlatformToolset` override discovery and project defaults.

MaxATM exporter: `python Tools\MaxATMExporter\test_atm_writer.py`; passed with Python 3.14.7 without 3ds Max. It emits temporary `.atm` files and `__pycache__` under the tool directory; remove these after the run.

HTTP fetch checks: `powershell -ExecutionPolicy Bypass -File Tests\HTTPTests\RunTlsVerificationTests.ps1`. It compiles the production curl fetch source into a small probe and checks response-buffer bounds, a trusted test CA, hostname mismatch, and an untrusted CA against loopback HTTPS servers. Test certificates are created in the current user's Personal store and removed in `finally`; the trust test uses a temporary PEM bundle and does not add a root to the Windows trust store. Pass `-VcVarsPath` when Visual Studio discovery is unavailable.

## Known setup gaps

The GitHub Actions Windows baseline is `.github/workflows/windows-build.yml`. It checks the repository out under a directory named `Antiquated` to satisfy legacy relative includes, installs the pinned D3DX NuGet package only on the Windows development/test runner, verifies its SHA-256, then runs the same root build/test command. The package license permits installation and use to develop and test applications solely for Windows; it places separate conditions on redistributable code. The workflow does not publish the SDK package or its binaries. See the [package license](https://www.nuget.org/packages/Microsoft.DXSDK.D3DX/9.29.952.8/License) and [package details](https://www.nuget.org/packages/Microsoft.DXSDK.D3DX/9.29.952.8). The first hosted run built all three solutions and removed generated outputs, but UIX could not start because the packaged D3DX runtime directories were absent from `PATH`. `BuildAndTestWindows.ps1` now adds those directories when present; a clean green rerun is pending.

There is still no root CMake project or artifact packaging step. Other existing `.lib`/DLL dependencies and runtimes require provenance and license review. Do not distribute SDK files without checking their terms.

The end-to-end command was verified on the configured host with `-PlatformToolset v145`: all three solutions built and the UIX, HTTP TLS and MaxATM exporter tests passed. It auto-detected the installed D3DX SDK. Runtime sample behavior and a clean supported worker remain unverified.
