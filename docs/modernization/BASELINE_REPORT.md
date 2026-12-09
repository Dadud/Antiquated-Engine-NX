# Baseline report

**Date:** 2026-12-08. Checkout: `main`, commit `5ba158bd5e392769e47a037730d1849f3ebbb50a`, same as fetched `origin/main`. Working tree was clean at start. Environment and commands: [build guide](BUILD_GUIDE.md).

## Results

| Check | Result | Limits |
|---|---|---|
| `Pub/Libraries.sln`, Debug Win32, v145 | Pass, exit 0 | Windows x86 build only. |
| `Tools/Tools.sln`, Debug Win32, v145 | Pass, exit 0 | ModelConverter/SceneEditor solution targets. |
| `Samples/Samples.sln`, Debug DX9 Win32, v145 | Pass, exit 0 | Build does not establish runtime graphics correctness. |
| UIX test project and executable | Pass: 42 tests, 163 checks, 66 images | Windows; expected missing-image cases log errors as test fixtures. |
| MaxATM exporter Python tests | Pass: model artifacts, compression, 32-bit indices and fake Max export | Python-only writer test; no 3ds Max application. |

The DX9 sample build initially needed D3DX headers. The SDK package and environment setup are documented in [build guide](BUILD_GUIDE.md). No repository source changes were needed to achieve the baseline.

## Not measured

No sample GUI was launched or visually inspected in this phase. No performance, memory, startup time, package size, warning count, sanitizer, fuzzing, graphics capture, audio device, physics regression, or clean-machine build was run. No x64/ARM64/Linux/macOS/mobile/browser target was built. The compile checks do not imply product support on any of those targets.

## Interpretation

The codebase is recoverable on this Windows host with local legacy SDK setup and a newer toolset override. Test coverage is narrow. The current UIX and Python tests are useful anchors for a future CI pipeline, but format compatibility and renderer behavior need independent regression fixtures.

## Modernization branch follow-up

The following checks were run on `dev` after the Phase 0 baseline. The HTTP translation unit is not part of the checked-in sample solution projects, so it was compiled directly.

| Check | Result | Limits |
|---|---|---|
| `Tests/HTTPTests/RunTlsVerificationTests.ps1` | Pass: trusted local CA, hostname mismatch and untrusted CA cases; response capacity, multiplication-overflow and public request input validation checks pass | Windows/MSVC local harness; does not cover queueing, file system failure, cancellation or concurrency. |
| `GameCommon/HTTP/HTTP.cpp` direct compile, MSVC v145 Win32 | Pass | Compile only; no linked application currently exercises these public HTTP request entry points in this checkout. |
| `Pub/Libraries.sln`, Debug Win32, v145 | Pass, exit 0 | Build outputs cleaned after verification. |
| `Samples/Samples.sln`, Debug DX9 Win32, v145 | Partial: HelloWorld, BasicInterface, BasicEngine and SkeletalAnim binaries linked; solution exit 1 | Milkdrop target cannot compile because `d3dx9.h`/`d3dx9math.h` are unavailable. Legacy runtime binaries were removed after build; samples were not launched. |

The branch at this report update is `dev` on the user's fork. HTTP TLS, response bounds and request-input hardening are committed there. This follow-up supersedes any earlier implication that all sample targets currently build in this environment.

The UIX test runner now discovers MSBuild through `vswhere` or `PATH`, and accepts explicit MSBuild/toolset overrides. The UIX harness passes 47 tests / 180 checks / 66 images after adding coverage for safe child deletion, edit-focus cleanup, reset with three pages, literal text in labels and text boxes, and zero-range scrollbar dragging; existing reference images remain unchanged. The separate Elemental project is not available in this workspace, so its compatibility build remains unverified.

The earlier partial Samples result above came from a direct build without passing `DXSDK_DIR`; it is superseded by this successful full solution build. The new root `BuildAndTestWindows.ps1 -PlatformToolset v145` workflow exited 0 on this configured host. It built `Pub/Libraries.sln`, `Tools/Tools.sln` and all `Samples/Samples.sln` targets, then passed the UIX harness (47 tests / 180 checks / 66 images), HTTP TLS integration tests (trusted CA, wrong hostname and untrusted CA), and MaxATM exporter Python tests. It auto-detected the local D3DX SDK. This verifies the configured machine only; it is not a clean-worker result. Builds emitted legacy dependency/debug-library warnings, but no build or test failed. Sample GUIs were not launched.

The first clean Windows Server 2022 GitHub Actions attempt compiled all three solutions but the UIX executable could not start because the D3DX runtime directories were missing from `PATH`. After the build/test script began adding the SDK package's x86 debug and release runtime paths, run 2 passed all three solutions, UIX (47 / 180 / 66), HTTP TLS verification/bounds/input tests, and MaxATM exporter tests. The cleanup step removed generated binaries and objects and verified the checkout was clean. The run log is archived as the `windows-build-test-log` artifact for workflow run 2 on the fork.

The local compatibility gate compiles public Win32 and x64 ABI assertions for Engine, Interface and System types; the measured layouts and architecture-specific policy are in [ABI_LAYOUTS.md](ABI_LAYOUTS.md). This is a compile-only x64 public-header report, not a product build. The gate also checks a golden ATM corpus covering v1 and v2 files by SHA-256 and semantic model/chunk summaries. The six fixtures include compressed/older data, a skinned model, a multi-submodel vehicle with LOD/collision, and large static models. The UIX harness initializes the DX9 engine and loads all six through production `ModelLoad`, checking runtime file and submodel stats. It also renders the v1 caveman model with a fixed camera and light, comparing against a checked-in 640x480 PNG golden. The full `BuildAndTestWindows.ps1 -PlatformToolset v145` run passed locally with all three solutions, the GameCommonUtilities smoke test, Win32/x64 ABI fixtures, UIX (48 tests / 182 checks / 67 images), six ATM loader checks, HTTP TLS and MaxATM exporter tests. Samples built but were not launched. The focused UIX run after adding production `MapFileLoad` fixtures passed valid v4 and v5 loading, malformed v5 headers, a truncated packet payload, all declared packet lengths 0 through 513 and all existing UIX checks (48 / 182 / 67). CMake/MSVC CTest passed the two utility targets on Win32 and x64, and CMake/GCC CTest passed on Linux x64. The new ABI and render gates have not run in GitHub Actions; clean-worker verification for these latest local changes remains open.

The root CMake targets mirror the existing Windows and Linux CodeUtil project source lists. Linux x64 configured and built under Ubuntu 24.04 WSL with GCC 13.3, CMake 3.28 and Ninja 1.11; CTest passed 1/1 without compiler warnings in the target. Windows Win32 and x64 configured and built with Visual Studio 2026/MSVC v145; each CTest smoke test passed 1/1, including pointer-width thread create/join. The Linux test covers production string helpers, long-path folder copying, panic formatting, and thread create/join. Folder-copy paths now allocate to required lengths and handle allocation failure, while `SysPanicIf` uses bounded formatting and prints the result as data. The additive thread API is available on Windows/Linux and HTTP joins its worker there. The old `SysCreateThread` remains for compatibility and still reports C4311 truncation on x64. Broader target parity, engine/runtime builds and clean-worker CMake validation remain open.

After adding synchronization around HTTP queue/lifecycle state, the full local `BuildAndTestWindows.ps1 -PlatformToolset v145` workflow passed again on 2026-12-08. This run includes all library, tool and DX9 sample builds; Win32/x64 ABI reports; UIX (48 tests / 182 checks / 67 images); HTTP TLS verification, response/input/admission checks, and concurrent queue calls; and MaxATM exporter tests. The HTTP probe launches 32 native threads for request admission and another 32 for concurrent `HTTPUpdate` calls; exactly 16 of the simultaneous requests were admitted, matching the fixed queue capacity. The probe uses a stub worker, so it does not prove live-worker race freedom or replace sanitizer stress. No GitHub Actions were run; the Windows workflow is parked under `.github/workflows-disabled/`.
