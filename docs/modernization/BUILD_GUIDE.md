# Build guide

## Verified host

Windows 11 host; Git; Visual Studio Build Tools 2026 (MSBuild 18.10.1, MSVC 14.51 / v145); Windows SDK 10.0.26100.0; Python 3.14.7; .NET SDK present. Ubuntu 24.04 is available through WSL with GCC 13.3, CMake 3.28 and Ninja 1.11 installed for the Linux CMake slice. This is a host-specific baseline, not the repository's declared toolchain. Projects declare older toolsets, use command-line override.

Legacy D3DX headers were installed user-locally from NuGet package `Microsoft.DXSDK.D3DX` 9.29.952.8 at `%LOCALAPPDATA%\AntiquatedEngine\DXSDK-9.29.952.8\Include`; `DXSDK_DIR` was set as a user environment variable. Legacy includes also expect a sibling path named `Antiquated`; a junction was created outside the repository pointing to this checkout. Do not commit either environment change.

## Build and test command (PowerShell)

```powershell
powershell -ExecutionPolicy Bypass -File .\BuildAndTestWindows.ps1 -PlatformToolset v145
```

The script discovers MSBuild from `PATH` or Visual Studio's `vswhere`, builds libraries (including `GameCommonUtilities`), tools and the `Debug DX9` Win32 samples in dependency order, then runs the GameCommon utilities smoke test, UIX, HTTP TLS and MaxATM exporter tests. Pass `-MSBuildPath` when discovery is unavailable, `-PlatformToolset` when project defaults do not match the installed compiler, or `-DXSDKDir` to select the legacy D3DX SDK. It detects the documented per-user SDK directory when present. `-SkipSamples` permits library/tool/test work on hosts without D3DX; it does not count as a full sample build. `-BuildOnly` omits tests. Set the sample app working directory to `Exe` when launching manually.

If using VS2022/MSVC v143, verify every project (notably `LinearMath`, which says `v120_xp`) in that environment before omitting the toolset override. Samples have no plain Debug solution configuration: the script uses `Debug DX9`.

## Tests / tools

UIX suite can also run independently with `powershell -ExecutionPolicy Bypass -File Tests\UIXTests\RunUIXTests.ps1 -PlatformToolset v145`. The runner discovers MSBuild through `vswhere` or `PATH`; `-MSBuildPath` and `-PlatformToolset` override discovery and project defaults.

The root build/test command also builds and runs `Tests\Compatibility\AbiLayoutTests.vcxproj` for Win32 and x64 public-header layout assertions. The x64 fixture is compile-only ABI evidence, not an x64 engine build; see [ABI_LAYOUTS.md](ABI_LAYOUTS.md). The MaxATM exporter test checks the hash and semantic summary in `Tests\Compatibility\ATM_V2_GOLDENS.json` for six tracked ATM v1/v2 assets. The DX9 UIX harness loads those files with production `ModelLoad` and compares a deterministic render of the caveman fixture against a checked-in PNG reference. The current UIX gate is 48 tests / 182 checks / 67 images.

MaxATM exporter: `python Tools\MaxATMExporter\test_atm_writer.py`; passed with Python 3.14.7 without 3ds Max. It emits temporary `.atm` files and `__pycache__` under the tool directory; remove these after the run.

HTTP fetch checks: `powershell -ExecutionPolicy Bypass -File Tests\HTTPTests\RunTlsVerificationTests.ps1`. It compiles the production curl fetch source into a small probe and checks response-buffer bounds, a trusted test CA, hostname mismatch, and an untrusted CA against loopback HTTPS servers. Test certificates are created in the current user's Personal store and removed in `finally`; the trust test uses a temporary PEM bundle and does not add a root to the Windows trust store. Pass `-VcVarsPath` when Visual Studio discovery is unavailable.

## Known setup gaps

The validated GitHub Actions Windows workflow definition is preserved at `.github/workflows-disabled/windows-build.yml` and is currently disabled: it is outside `.github/workflows`, so it will not run on pushes or pull requests. When re-enabled, it checks the repository out under a directory named `Antiquated` to satisfy legacy relative includes, installs the pinned D3DX NuGet package only on the Windows development/test runner, verifies its SHA-256, then runs the same root build/test command. The package license permits installation and use to develop and test applications solely for Windows; it places separate conditions on redistributable code. The workflow does not publish the SDK package or its binaries. See the [package license](https://www.nuget.org/packages/Microsoft.DXSDK.D3DX/9.29.952.8/License) and [package details](https://www.nuget.org/packages/Microsoft.DXSDK.D3DX/9.29.952.8). Run 2 on the fork passed all three solutions, UIX (47 tests / 180 checks / 66 images), HTTP TLS, and MaxATM exporter tests, then cleaned generated outputs and confirmed a clean checkout. Run 1 exposed the missing D3DX runtime search path; `BuildAndTestWindows.ps1` now adds the package's x86 runtime directories when present.

The root CMake build provides `CodeUtilLinux` on Linux or `CodeUtilWindows` on Windows, plus `GameCommonUtilities` on both. CTest has a smoke test for each utility layer. It does not build the full engine, Windows tools/samples, applications or packages; see the [build parity matrix](BUILD_PARITY.md) for exact target coverage and gaps. In Ubuntu 24.04 on WSL, run `cmake -S . -B "$HOME/.cache/antiquated-engine-cmake" -G Ninja -DCMAKE_BUILD_TYPE=Debug`, `cmake --build "$HOME/.cache/antiquated-engine-cmake"`, and `ctest --test-dir "$HOME/.cache/antiquated-engine-cmake" --output-on-failure`. This build has no network-fetched dependencies and passed with GCC 13.3, CMake 3.28 and Ninja 1.11. Windows CMake builds passed locally for Win32 and x64 with Visual Studio 2026/MSVC v145; configure with `-G "Visual Studio 18 2026" -A Win32` (or `-A x64`), then build Debug and run `ctest -C Debug --output-on-failure`. `SysCreateThreadExWithContext` passes a full `void*` context and its CTest smoke check passes on Windows Win32/x64 and Linux x64. HTTP continues to use `SysCreateThreadEx` with a null context and joins its worker before freeing request state. The legacy `SysCreateThread` remains unchanged and emits C4311 on x64 because its 32-bit return type cannot hold a `HANDLE`; remaining pointer-argument callers need migration to the context API and explicit lifecycle handling. These smoke tests do not establish engine-wide x64 support. Other existing `.lib`/DLL dependencies and runtimes require provenance and license review. Do not distribute SDK files without checking their terms.

The end-to-end command was verified on the configured host with `-PlatformToolset v145`: all three solutions built and the UIX, HTTP TLS and MaxATM exporter tests passed. It auto-detected the installed D3DX SDK. Runtime sample behavior and a clean supported worker remain unverified.
