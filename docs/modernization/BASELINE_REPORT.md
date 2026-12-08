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
