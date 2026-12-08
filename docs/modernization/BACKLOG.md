# Actionable backlog

Priority: **P0** blocks safe use; **P1** foundation; **P2** capability; **P3** optional. Estimates are person-weeks; measure after discovery. Every task needs a named owner before scheduling.

## P0 — Security and safety

### M0-01: Restore TLS peer verification
- **Current:** The curl backend previously disabled peer verification. On `dev`, the implementation now enables peer and hostname verification, requests the native Windows CA store, accepts an optional PEM trust bundle through `ANTIQUE_HTTP_CA_BUNDLE`, and maps certificate verification failures to the existing `-3` callback result.
- **Change:** Enable peer and host verification, define CA configuration and remove release insecure switches.
- **Why/options:** Required for authenticated HTTPS; platform trust adapters can be evaluated later.
- **Dependencies:** identify exact curl TLS backend and Windows/Linux CA paths.
- **Estimate:** 1–2 weeks. **Compatibility:** preserve callbacks; fail closed.
- **Acceptance/tests:** trusted local CA works; expired, self-signed, wrong-host and MITM certs fail; legacy callers receive a documented failure callback.

### M0-02: Bound HTTP queues, buffers and writes
- **Current:** The curl write callback checks `size * count` overflow, response capacity, null buffers, short disk writes, and output-close errors; the local HTTP probe covers capacity and multiplication-overflow boundaries. Public GET/POST/file-fetch entry points reject null URLs, invalid POST body lengths/pointers, and filenames that exceed the fixed path field. The 16 KB cap remains. Queue state and the pending-job pointer are shared between the worker and `HTTPUpdate` without synchronization; shutdown uses a fixed sleep instead of joining the worker, and reinitialization does not clear the shutdown flag. Queue-full reporting, cancellation, allocation-failure handling, and concurrency still need work.
- **Change:** explicit bounded request/response objects, checked arithmetic/writes, cancellation and clear overflow errors.
- **Options:** retain single worker first vs thread pool later.
- **Dependencies:** M0-01, caller inventory, and a portable worker join/wait primitive (none is declared in `Pub/Include/System.h` today). **Estimate:** 2–4 weeks. **P1** if compatibility tests show broad caller dependencies.
- **Acceptance/tests:** boundary sizes, path lengths, disk-full/short-write, timeout, cancellation, shutdown and concurrent stress tests pass without races/leaks.

### M0-03: Repair UIX lifetime and text safety
- **Current:** dangling child/focus pointers, ambiguous texture ownership, destructor omission and unsafe fixed formatting/text buffers remain. Additive `UIX::DeleteChildObject` offers opt-in detach-before-delete and active edit-handler cleanup; `UIX::ResetSafely` clears pages and keyboard focus in a stable loop; `UIX::AddTextLiteral` and `UIXTextBox::SetTextLiteral` safely render literal percent signs and cap long text to the downstream formatter's buffer; `UIXHorizScrollbar::SetZeroRangeSafe` prevents zero-range drag division. The UIX harness covers these APIs. Legacy behavior remains unchanged, and other lifetime/text defects remain open.
- **Change:** explicit ownership contracts, erase references on destroy, bounded formatting, safe text API, zero-range handling.
- **Options:** additive safe APIs plus legacy adapters; do not break existing handles.
- **Dependencies:** UIX harness. **Estimate:** 3–5 weeks. **P0.**
- **Acceptance/tests:** regression for every defect; ASan where available; existing 42/163/66 baseline remains green; Elemental build requested by root policy.

## P1 — Reproducibility and compatibility

### M1-01: Make build/test entry points configurable
- **Current:** `BuildAndTestWindows.ps1` discovers MSBuild through `vswhere`/`PATH`, accepts toolset and D3DX SDK overrides, and has passed all three solutions plus UIX, HTTP TLS and Python exporter tests on the configured host. The first clean CI run built all three solutions but the UIX executable could not start because the D3DX runtime directory was missing from `PATH`; the script now adds the package's x86 debug/release runtime directories when present. A green clean-worker run is still pending.
- **Change:** keep the build/test entry point configurable and document the legacy SDK setup; finish clean-worker validation without embedding personal paths.
- **Options:** Visual Studio projects and CMake are equal first-class builds; use parity gates so neither silently becomes the only supported path.
- **Dependencies:** license review of NuGet SDK. **Estimate:** 1–2 weeks.
- **Acceptance/tests:** one documented command builds libs/tools/samples/tests on a clean supported Windows worker; no user-specific absolute paths. Host validation passes; clean-worker acceptance remains open.

### M1-02: Add Windows CI baseline
- **Current:** `.github/workflows/windows-build.yml` runs on `dev` pushes, pull requests and manual dispatch with a Windows 2022 runner, pinned MSVC v143, Python 3.14 and the SHA-256-pinned Microsoft D3DX NuGet package; it builds all three solutions, runs UIX/HTTP TLS/Python tests, checks that generated outputs can be cleaned, and archives the transcript. The first hosted run built all solutions, then exposed the missing D3DX runtime search path during UIX startup. The runner script now adds the package's x86 runtime directories; a green rerun is pending.
- **Change:** retain an actionable, reproducible hosted Windows build/test gate and keep its dependency installation within the package's Windows development/test license.
- **Dependencies:** M1-01. **Estimate:** 1–2 weeks.
- **Acceptance:** clean checkout pass; pinned runner/toolset; failures actionable; no generated files dirty. The first run's output cleanup passed, but the complete hosted test gate remains open until a green rerun.

### M1-03: Capture ABI, ATM and renderer contracts
- **Change:** public header layout fixtures, ATM golden corpus/hash/semantic checks, representative DX9 images.
- **Options:** compile fixture for shipped consumers when available.
- **Dependencies:** access to redistributable assets. **Estimate:** 2–4 weeks.
- **Acceptance:** intentional format/API changes require reviewed fixture update; old build reads all known files.

### M1-04: Build dependency SBOM and license inventory
- **Current:** multiple vendored headers, binaries and SDKs; root MIT is not sufficient evidence for all.
- **Change:** record source, version, hashes, license, patch delta, platform and redistribution constraints.
- **Estimate:** 2–3 weeks. **Acceptance:** every shipped binary/header traced; blockers assigned before packaging.

### M1-05: Parser hardening and fuzz harness
- **Scope:** ATM, scene/map and archive loaders.
- **Dependencies:** parser inventory; synthetic/masked assets. **Estimate:** 3–5 weeks.
- **Acceptance:** malformed corpus fails boundedly; sanitizer fuzz smoke in CI; valid legacy corpus unchanged.

## P2 — Portability and core architecture

### M2-01: Add root CMake alternate build
- **Change:** build portable libraries and tests first; legacy VS projects remain authoritative for old consumers.
- **Research:** CMake toolchain files/presets: https://cmake.org/cmake/help/latest/manual/cmake-toolchains.7.html.
- **Estimate:** 4–8 weeks. **Acceptance:** parity for selected portable targets; no hidden network fetch; configure is reproducible.

### M2-02: Define platform service interfaces and SDL3 Windows pilot
- **Scope:** window/events/input/timer/filesystem/audio boundaries.
- **Options:** SDL3 broad host coverage; native Win32 kept as adapter for old renderer.
- **Estimate:** 4–7 weeks. **Acceptance:** sample runs both old host and new host without public ABI break.

### M2-03: Linux x64 headless and desktop build
- **Dependencies:** M2-01/02, Linux CI. **Estimate:** 5–9 weeks.
- **Acceptance:** core tests, headless server, desktop sample; documented distro/dependency matrix and real driver test.

### M2-04: Introduce additive renderer seam and backend prototype
- **Compare:** bgfx, Sokol, Diligent, Dawn/wgpu-native where WebGPU requirement exists.
- **Dependencies:** M1-03 golden scenes. **Estimate:** 6–10 weeks.
- **Acceptance:** measured feature mapping, frame/image comparison, build/dependency/license report; no replacement selection by assumption.

### M2-05: Modern asset interchange prototype
- **Scope:** glTF 2.0 importer, KTX2 texture path, meshoptimizer evaluation; ATM read retained.
- **Dependencies:** asset corpus, M1-03/05. **Estimate:** 4–8 weeks.
- **Acceptance:** representative content roundtrip/visual tests, load/memory/size comparison, unsupported extensions reported.

### M2-06: Audio adapter and codec boundary
- **Current:** BASS/Marmalade legacy plus Opus/Speex core; no portable full stack.
- **Change:** separate device/mixer interface from codecs; compare SDL audio/native APIs.
- **Dependencies:** license inventory, product latency/feature requirements. **Estimate:** 4–8 weeks.
- **Acceptance:** Windows/Linux playback/capture tests, device loss/reconnect, voice codec quality/latency benchmarks.

## P3 — Product-dependent

### M3-01: Android arm64 then x86_64
- **Dependencies:** portable core, NDK/CMake, renderer/mobile shell. **Estimate:** 8–14 weeks initial.
- **Acceptance:** device lifecycle, touch, audio, package and performance gates per ABI.

### M3-02: macOS universal and iOS
- **Dependencies:** Apple hardware/Xcode, Metal-capable renderer, signing ownership. **Estimate:** 10–20 weeks per product scope.
- **Acceptance:** arm64 and x86_64 slices tested where included; iOS lifecycle/input/audio and release signing verified.

### M3-03: WebAssembly WebGPU and WebGL2 fallback
- **Dependencies:** browser-safe architecture, Emscripten, renderer prototype. **Estimate:** 8–16 weeks initial.
- **Acceptance:** named-browser matrix, async persistence/input/audio tests, bundle/load limits; capability fallback.

### M3-04: Optional AI/MCP editor tools
- **Dependencies:** tool/editor command model and security review. **Estimate:** 4–8 weeks prototype.
- **Acceptance:** local/offline operation, scoped tools, approval for writes, fake-provider tests, credential redaction and SSRF protection.

## Upstream issue links

[Issues #1–8](https://github.com/OldAntelopes/Antiquated-Engine/issues) include normal mapping, OpenGL, scene management, optimization, cascades, DX11+, skeletal animation and vehicle behavior. [#10–13](https://github.com/OldAntelopes/Antiquated-Engine/issues) cover Milkdrop texture/FFT/NS-EEL/transitions. One merged PR: [#9](https://github.com/OldAntelopes/Antiquated-Engine/pull/9), VS2020 build fixes. Open issues are not assumed to match current code; verify each in runtime.
