# Antiquated Engine modernization: Phase 0

**Status:** Phase 0 complete; implementation underway on the fork's `dev` branch. **Audit date:** 2026-12-08.

## Purpose and guardrails

This plan maps a path from the existing Windows/Win32, DirectX 9 focused engine toward maintainable multiplatform builds without invalidating existing games. Preserve C ABI entry points, integer handles, enum values, serialized layouts, ATM v2 loading, and the working Win32 DX9 path. New APIs should be additive and versioned. No backend, dependency, license, or support matrix is approved merely by appearing here. Keep vendored code read-only; see root `AGENTS.md`.

Phase 0 is a source map, focused implementation audit, current-host build/test baseline, research, and backlog. It is not a line-by-line audit of every vendored file, a performance study, a complete game audit, or a guarantee of platform support. Existing shipped game sources and services are unavailable here.

## Current findings

- The upstream `main` checkout was current at `5ba158bd5e392769e47a037730d1849f3ebbb50a` (2026-12-05). 12 open issues and one merged PR were found; see [backlog](BACKLOG.md).
- The live renderer is Direct3D 9 on Win32. Other renderer paths/configurations are partial or experimental.
- The original Phase 0 baseline built libraries, tools and samples with MSVC v145; the UIX suite passed 42 tests / 163 checks / 66 images; MaxATM exporter Python tests passed. Since then, HTTP TLS and input/buffer hardening have landed. The current full Samples solution still has a Milkdrop dependency on unavailable legacy D3DX headers; several core DX9 samples build. Runtime visual samples, performance, other OSes/architectures, and sanitizers have not been exercised. See [baseline](BASELINE_REPORT.md).
- HTTP TLS peer and hostname verification are enabled and covered by a local integration test. Download callback bounds/writes and request input checks have been hardened; queue-full behavior, cancellation and concurrency remain open. See [security](SECURITY.md) and [backlog](BACKLOG.md).
- The first-party CMake build covers Windows and Linux CodeUtil libraries plus the portable `GameCommonUtilities` library, with CTest smoke executables. Matching Visual Studio project coverage exists for the utility sources. Local builds pass on Windows Win32/x64 and Linux x64; there is still no full CMake engine/application build or automated clean-worker parity gate. `SysCreateThreadExWithContext` adds a full `void*` callback context alongside the pointer-width handle API; its smoke check passes on Windows Win32/x64 and Linux x64. Existing internal callers still need migration with lifecycle checks; the legacy API remains unchanged and Marmalade join behavior is unresolved. A Windows CI baseline was validated, but its workflow definition is parked under `.github/workflows-disabled/` at the user's request; there is no automated cross-platform product matrix, renderer abstraction, or cross-platform application shell.
- The public API is widely C-style and legacy consumers are stated to include The Universal and Elemental. Their complete source and release validation are unavailable.

## Decisions proposed for validation

1. Keep DX9 Win32 as the compatibility backend while establishing API/behavior tests and golden image/asset fixtures.
2. Maintain Visual Studio project files and CMake as equal first-class build systems. Bring them to parity through an explicit target matrix and CI gates; build portable core and dependencies before runtime ports, then add SDL3 host/input/audio/window adapters.
3. Prototype a renderer seam with one representative scene and benchmark. Evaluate bgfx first for BYO-engine backend coverage; compare Sokol for a minimal scope and Diligent for a feature-rich abstraction. Do not select based on platform matrix alone. Require a DX9 interop/parallel migration strategy and compare shader/resource mapping costs. See [rendering](RENDERING.md).
4. Keep ATM v2 read-compatible. Add format identification/versioning, validation, and converter-driven migration; prototype glTF 2.0 as an interchange format, KTX2 for textures, and optional meshoptimizer compression. No in-place conversion of shipped content.
5. Extract platform-neutral networking contracts from existing callbacks, preserve protocol compatibility, and offer optional ENet/WebRTC/Steam adapters only after requirements and licenses are confirmed.
6. AI integrations are optional, user-configured adapters. Use a bounded local tool broker, explicit confirmation for writes/network actions, local-first data policy, and no implicit model dependency. See [AI integration](AI_INTEGRATION.md).
7. Use a new small 3D game as the end-to-end showcase: create from a template, build a scene, add assets and input, package and run across targets. Treat it as an acceptance app, not a compatibility replacement for existing games.
8. Use a hybrid renderer strategy: share a renderer layer wherever it meets required features, and add native backends where it does not. Preserve the DX9 path while prototyping and validating the new layer.
9. Keep ATM v2 readable and stable. Add project/scene manifests separately; do not make ATM v3 a prerequisite for modernization.
10. Validate the broad target matrix as a coordinated release. Each platform still needs its own build, package, automated smoke, hardware/browser and compatibility gates before the coordinated ship decision.

## Deliverables

- [Source audit](SOURCE_AUDIT.md), [build guide](BUILD_GUIDE.md), [baseline](BASELINE_REPORT.md)
- [Architecture](ARCHITECTURE.md), [platform matrix](PLATFORM_SUPPORT.md), [rendering comparison](RENDERING.md)
- [Asset pipeline](ASSET_PIPELINE.md), [networking](NETWORKING.md), [AI integration](AI_INTEGRATION.md)
- [Legacy compatibility](LEGACY_COMPATIBILITY.md), [dependencies](DEPENDENCIES.md), [security](SECURITY.md)
- [Roadmap](ROADMAP.md), [backlog](BACKLOG.md), [risks](RISKS.md), [design philosophy](DESIGN_PHILOSOPHY.md)

## Immediate next actions

TLS verification, HTTP bounds/input checks and request admission, deterministic Windows build/test entry points, the Windows CI baseline, Win32/x64 public-header ABI fixtures, ATM v1/v2 goldens, production DX9 loader checks and one representative DX9 scene golden are implemented locally on `dev`. The Windows workflow is disabled and preserved under `.github/workflows-disabled/`; no GitHub Actions were run for the current local changes. CMake and Visual Studio now build the same portable `GameCommonUtilities` sources; Win32, x64 and Linux x64 smoke checks pass. This is utility-layer evidence, not engine or product platform support. HTTP uses the new pointer-width create/join API on Windows/Linux. The legacy 32-bit thread API remains unchanged and Marmalade join support is unresolved. Continue the dependency SBOM/license inventory in parallel; unresolved proprietary dependency provenance remains a packaging/release gate, not a prerequisite for isolated portable-core work. Next expand the portable core and define the SDL3 service pilot while preserving first-class CMake/Visual Studio parity; review shipped-game compatibility at each phase boundary.

## Research references

See the linked technical docs for primary source references. Platform claims are capability evidence, not a guarantee that this engine or every backend works there. Recheck upstream platform status, browser APIs, toolchain requirements, and license terms when each milestone is approved.
