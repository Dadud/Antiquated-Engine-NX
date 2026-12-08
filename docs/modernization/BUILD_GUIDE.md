# Build guide

## Verified host

Windows 11 host; Git; Visual Studio Build Tools 2026 (MSBuild 18.10.1, MSVC 14.51 / v145); Windows SDK 10.0.26100.0; Python 3.14.7; .NET SDK present. This is a host-specific baseline, not the repository's declared toolchain. Projects declare older toolsets, use command-line override. CMake was not installed on PATH at audit.

Legacy D3DX headers were installed user-locally from NuGet package `Microsoft.DXSDK.D3DX` 9.29.952.8 at `%LOCALAPPDATA%\AntiquatedEngine\DXSDK-9.29.952.8\Include`; `DXSDK_DIR` was set as a user environment variable. Legacy includes also expect a sibling path named `Antiquated`; a junction was created outside the repository pointing to this checkout. Do not commit either environment change.

## Build commands (PowerShell)

```powershell
$msbuild = 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\MSBuild\Current\Bin\MSBuild.exe'
$repo = (Get-Location).Path
$env:DXSDK_DIR = "$env:LOCALAPPDATA\AntiquatedEngine\DXSDK-9.29.952.8\"
& $msbuild Pub\Libraries.sln /m /p:Configuration=Debug /p:Platform=Win32 /p:PlatformToolset=v145
& $msbuild Tools\Tools.sln /m /p:Configuration=Debug /p:Platform=Win32 /p:PlatformToolset=v145
& $msbuild Samples\Samples.sln /m /p:Configuration='Debug DX9' /p:Platform=Win32 /p:PlatformToolset=v145 /p:DXSDK_DIR="$env:DXSDK_DIR"
```

Each command exited 0 during baseline. If using VS2022/MSVC v143, omit the toolset override only after verifying all projects (notably `LinearMath`, which says `v120_xp`) in that environment. Samples have no plain Debug solution configuration: use `Debug DX9`. Set app working directory to `Exe`.

## Tests / tools

UIX suite: build `Tests\UIXTests\UIXTests.vcxproj` Debug Win32 with `/p:PlatformToolset=v145`, then run `Tests\UIXTests\Out\UIXTestsD.exe` with working directory `Exe`. Baseline was run from `Exe` and passed 42 tests / 163 checks / 66 images. `RunUIXTests.ps1` currently hard-codes a VS2022 Community MSBuild path and does not override toolset; adapt its parameters in a later build-infrastructure task rather than assuming it works on a new host.

MaxATM exporter: `python Tools\MaxATMExporter\test_atm_writer.py`; passed with Python 3.14.7 without 3ds Max. It emits temporary `.atm` files and `__pycache__` under the tool directory; remove these after the run.

HTTP fetch checks: `powershell -ExecutionPolicy Bypass -File Tests\HTTPTests\RunTlsVerificationTests.ps1`. It compiles the production curl fetch source into a small probe and checks response-buffer bounds, a trusted test CA, hostname mismatch, and an untrusted CA against loopback HTTPS servers. Test certificates are created in the current user's Personal store and removed in `finally`; the trust test uses a temporary PEM bundle and does not add a root to the Windows trust store. Pass `-VcVarsPath` when Visual Studio discovery is unavailable.

## Known setup gaps

There is no pinned dependency bootstrap, root CMake project, CI workflow, artifact packaging step, reproducible environment manifest, or automated clean-room test. Existing `.lib`/DLL dependencies and runtimes require provenance and license review. Do not distribute SDK files without checking their terms.
