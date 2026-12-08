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
