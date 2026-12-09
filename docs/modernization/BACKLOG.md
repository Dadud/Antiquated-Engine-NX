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
- **Current:** The curl write callback checks `size * count` overflow, response capacity, null buffers, short disk writes, and output-close errors; the local HTTP probe covers capacity and multiplication-overflow boundaries. Public GET/POST/file-fetch entry points reject null URLs, invalid POST body lengths/pointers, filenames that exceed the fixed path field, uninitialized use, full queue and required-allocation failure. Request slots are published after allocation, `HTTPPostEx` applies its requested timeout, and the probe covers admission cases. An additive pointer-width `SysCreateThreadEx`/`SysJoinThread` is implemented and tested on Windows/Linux; HTTP uses it and waits for its worker before releasing state. A private lock now protects request slots, pending-job handoff, completion state and lifecycle flags; only one `HTTPUpdate` call runs at a time, callbacks remain outside the lock, and shutdown waits for updates or defers cleanup when called from a callback. The Windows probe adds concurrent request admission/update calls and callback-triggered shutdown coverage. The Marmalade adapter has no verified join operation and retains its legacy sleep path. Live-worker concurrency stress, sanitizer coverage, cancellation, disk-write failure injection and callback semantics on rejected requests remain open.
- **Change:** explicit bounded request/response objects, checked arithmetic/writes, cancellation and clear overflow errors.
- **Options:** retain single worker first vs thread pool later.
- **Dependencies:** M0-01 and caller inventory. Queue/state synchronization is implemented with platform atomics; the additive blocking join is available on Windows/Linux, while Marmalade lifecycle support remains unresolved. **Estimate:** 2–4 weeks. **P1** if compatibility tests show broad caller dependencies.
- **Acceptance/tests:** boundary sizes, path lengths, disk-full/short-write, timeout, cancellation, shutdown and concurrent stress tests pass without races/leaks.

### M0-03: Repair UIX lifetime and text safety
- **Current:** dangling child/focus pointers, ambiguous texture ownership, destructor omission and unsafe fixed formatting/text buffers remain. Additive `UIX::DeleteChildObject` offers opt-in detach-before-delete and active edit-handler cleanup; `UIX::ResetSafely` clears pages and keyboard focus in a stable loop; `UIX::AddTextLiteral` and `UIXTextBox::SetTextLiteral` safely render literal percent signs and cap long text to the downstream formatter's buffer; `UIXHorizScrollbar::SetZeroRangeSafe` prevents zero-range drag division. The UIX harness covers these APIs. Legacy behavior remains unchanged, and other lifetime/text defects remain open.
- **Change:** explicit ownership contracts, erase references on destroy, bounded formatting, safe text API, zero-range handling.
- **Options:** additive safe APIs plus legacy adapters; do not break existing handles.
- **Dependencies:** UIX harness. **Estimate:** 3–5 weeks. **P0.**
- **Acceptance/tests:** regression for every defect; ASan where available; current UIX suite (48 tests / 182 checks / 67 images) remains green; Elemental build requested by root policy.

## P1 — Reproducibility and compatibility

### M1-01: Make build/test entry points configurable
- **Current:** `BuildAndTestWindows.ps1` discovers MSBuild through `vswhere`/`PATH`, accepts toolset and D3DX SDK overrides, and passes all three solutions plus UIX, HTTP TLS and Python exporter tests on both the configured host and a clean Windows Server 2022 GitHub runner. The first runner attempt identified a missing D3DX runtime search path; the script now adds the package's x86 debug/release runtime directories when present. The green clean-worker run verified generated-output cleanup and a clean checkout.
- **Change:** keep the build/test entry point configurable and document the legacy SDK setup; finish clean-worker validation without embedding personal paths.
- **Options:** Visual Studio projects and CMake are equal first-class builds; use parity gates so neither silently becomes the only supported path.
- **Dependencies:** license review of NuGet SDK. **Estimate:** 1–2 weeks.
- **Acceptance/tests:** one documented command builds libs/tools/samples/tests on a clean supported Windows worker; no user-specific absolute paths. Met by the Windows 2022 hosted run at commit `8d886689a8defe759da69eb64f47775f0e9e6ae2`; UIX 47/180/66, HTTP TLS cases and MaxATM exporter tests all passed, with generated outputs cleaned and the checkout verified clean.

### M1-02: Add Windows CI baseline
- **Current:** `.github/workflows-disabled/windows-build.yml` preserves the validated workflow definition outside GitHub's active workflow directory, so pushes and pull requests do not run Actions. Before it was parked at the user's request, run 2 passed all steps on commit `8d886689a8defe759da69eb64f47775f0e9e6ae2` using a Windows 2022 runner, pinned MSVC v143, Python 3.14 and the SHA-256-pinned Microsoft D3DX NuGet package. It built all three solutions, ran UIX/HTTP TLS/Python tests, checked generated-output cleanup, and archived the transcript.
- **Change:** retain an actionable, reproducible hosted Windows build/test gate and keep its dependency installation within the package's Windows development/test license.
- **Dependencies:** M1-01. **Estimate:** 1–2 weeks.
- **Acceptance:** clean checkout pass; pinned runner/toolset; failures actionable; no generated files dirty. Historically met by Windows 2022 run 2; the workflow remains disabled until requested. Run 1's missing runtime path was corrected before the green run.

### M1-03: Capture ABI, ATM and renderer contracts
- **Current:** `Tests/Compatibility/AbiLayoutTests.cpp` compile-checks Win32 and x64 consumer layouts, key field offsets and enum values across public Engine/Interface/System types. `docs/modernization/ABI_LAYOUTS.md` records the architecture-specific x64 baseline; pointer-bearing `INTERFACE_TRUETYPE_PARAMS` is 28 bytes on Win32 and 40 bytes on x64. This is header-layout evidence only, not x64 engine support. `ATM_V2_GOLDENS.json` pins byte hashes, versions, model/sub-model types, chunk IDs and mesh counts for six tracked legacy/v2 files, including v1 layouts, skinning, LOD/collision and newer chunks. The DX9 UIX harness initializes the production engine and loads all six corpus files through `ModelLoad`, checking runtime stats. A deterministic DX9 golden renders the production ATM v1 caveman model from a fixed camera and light. The local UIX contract is now 67 images.
- **Change:** public header layout fixtures, ATM golden corpus/hash/semantic checks, representative DX9 images.
- **Options:** compile fixture for shipped consumers when available.
- **Dependencies:** access to redistributable assets. **Estimate:** 2–4 weeks.
- **Acceptance:** intentional format/API changes require reviewed fixture update; old build reads all known files. Win32/x64 public-header reports, ATM corpus, production-loader and one representative scene-render fixture are in place; x64 product builds remain open.

### M1-03 follow-up gates
- None for header layout. Extend the report when more public structs or supported consumer configurations are identified; do not imply the compile-only x64 report is product support.

### M1-04: Build dependency SBOM and license inventory
- **Current:** first-pass source-backed inventory is in `docs/modernization/THIRD_PARTY_INVENTORY.md`; `THIRD_PARTY_BINARY_HASHES.csv` records size and SHA-256 for every tracked `.lib`, `.dll`, `.so`, `.dylib` and `.a`; `THIRD_PARTY_HEADER_HASHES.csv` records size and SHA-256 for 875 tracked headers under the vendored trees enumerated in `AGENTS.md`. `generate_third_party_spdx.py` enforces exact Git path coverage for both manifests and generates `THIRD_PARTY_SPDX_DRAFT.json`, a schema-validated SPDX 2.3 file-level draft for all 928 files. The file-level draft does not identify source packages or prove licenses, notices or redistribution rights. FBX, Steamworks, Oculus, FTDI, DirectX SDK binaries, OpenSSL/JPEG provenance and Milkdrop ancestry still need owner-backed resolution.
- **Change:** record source, version, hashes, license, patch delta, platform and redistribution constraints.
- **Estimate:** 2–3 weeks. **Acceptance:** every shipped binary/header traced; SPDX/CycloneDX package/file links and license evidence verified; blockers assigned before packaging.

### M1-05: Parser hardening and fuzz harness
- **Current:** ATM loading checks the fixed header and declared header sizes before using their offsets, bounds decompressed sizes, and turns zlib decompression failures into a normal load failure; `ModelLoadFromMem` rejects null/short filenames and undersized ATM buffers before suffix indexing. A preflight walks every chunk boundary using overflow-safe element-size arithmetic before the legacy chunk processors run. Archive mounting validates the signature/header, TOC count and entry reads, NUL-terminated names, file ranges and path lengths before replacing mounted state. `MapFileLoad` bounds header and packet reads to the file, caps packets to its fixed buffer, validates the message code, guards packet-handler registration and dispatch indices, and rejects nonfinite/nonpositive v5 scales, nonpositive tile sizes and unknown coordinate modes before changing map settings. The production DX9 harness rejects four malformed ATM inputs and three malformed archive inputs, loads and reads a valid archive fixture, and preserves the six-file ATM v1/v2 corpus. Synthetic production-loader fixtures cover valid v4 and v5 maps, malformed v5 header values, truncated payloads, and every declared packet length from 0 through 513 (the fixed packet buffer boundary); a checked-in real map corpus, broader format corpus and sanitizer fuzzing remain open.
- **Scope:** ATM, scene/map and archive loaders.
- **Dependencies:** parser inventory; synthetic/masked assets. **Estimate:** 3–5 weeks.
- **Acceptance:** malformed corpus fails boundedly; sanitizer fuzz smoke in CI; valid legacy corpus unchanged.

## P2 — Portability and core architecture

### M2-01: Add root CMake first-class build
- **Current:** root `CMakeLists.txt` builds the existing Windows `CodeUtil` and Linux `CodeUtilLinux` source sets plus a shared `GameCommonUtilities` target containing `SortedList.cpp` and `StringFunctions.cpp`, without fetching dependencies. Those two GameCommon source files are mirrored in `Pub/Projects/GameCommonUtilities.vcxproj`, and `BuildAndTestWindows.ps1` builds/runs their Win32 smoke test. CMake/MSVC smoke tests pass on Windows Win32 and x64; CMake/GCC CTest passes on Linux x64. The test covers sort order and 32-bit unsigned number formatting; the formatter's `%ld` portability issue is corrected to `%u`. Full engine parity, clean-worker gates and other platform targets remain open.
- **Change:** expand coverage to the selected portable libraries and tests; keep CMake and Visual Studio project files equally supported, with an explicit parity matrix and equivalent build/test gates.
- **Research:** CMake toolchain files/presets: https://cmake.org/cmake/help/latest/manual/cmake-toolchains.7.html.
- **Estimate:** 4–8 weeks. **Acceptance:** parity for selected portable targets; no hidden network fetch; configure is reproducible; documented CI proves both build systems. Initial parity now covers CodeUtil on Windows/Linux and GameCommonUtilities on Windows/Linux. Full engine parity and clean-worker CI gates remain open.
- **Status matrix:** see [`BUILD_PARITY.md`](BUILD_PARITY.md); the project fails fast outside Windows/Linux until additional CMake platforms are implemented.

### M2-02: Define platform service interfaces and SDL3 Windows pilot
- **Current:** the Win32/x64 CMake CodeUtil builds provide utility-layer compile evidence. Additive `SysCreateThreadEx`/`SysJoinThread` carry pointer-width thread handles on Windows/Linux and are exercised by CTest and the HTTP worker, which passes a null context. The callback type is still `long (*)(long)`, so it cannot safely carry a 64-bit object pointer through the callback argument on Win64. Existing WebServer extra-listener and GenericDB workers pass object pointers this way; they must not be migrated by changing only the handle field. Add a pointer-safe callback API, then migrate callers with explicit ownership/join behavior. The legacy `SysCreateThread` API remains unchanged for compatibility and still truncates returned handles on x64. Marmalade join behavior remains unresolved.
- **Scope:** window/events/input/timer/filesystem/audio boundaries, including thread handle and lifecycle services.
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

### M2-07: Build the cross-platform showcase game workflow
- **Current:** `00_HelloWorld` demonstrates only the legacy Interface window/frame loop; `02_BasicEngine` renders a legacy ATM model through the existing Engine; `03_ArcadeGameSample` is an unfinished placeholder excluded from `Samples.sln`. There is no project template or modern app path that covers the selected create-to-run workflow.
- **Change:** create a new small 3D game as the acceptance app. It must start from a reusable project template, build a scene, add assets and input, then package and run. Keep it separate from shipped games and preserve ATM v2 reading. AI/MCP creation tools remain separate optional tools, outside this game flow.
- **Renderer/build strategy:** use the shared renderer layer where its feature set is sufficient and native backends where required. Keep CMake and Visual Studio builds first-class with matching target coverage.
- **Sequencing:** begin the project/template and workflow contract alongside portable-core and platform-service work; do not make dependency-provenance completion a prerequisite for isolated workflow prototyping. Integrate asset, renderer and platform work as those interfaces become available. Deliver support for the full selected matrix together, with platform-specific evidence gathered throughout.
- **Target matrix:** Windows x64/ARM64, Linux x64/ARM64, SteamOS/handheld PCs, macOS Intel/Apple Silicon, Android, iOS/iPadOS, WebAssembly WebGPU with WebGL 2 fallback where practical, and headless Windows/Linux dedicated-server builds.
- **Dependencies:** M2-01/02 establish project/build and host services; M2-04 establishes renderer contracts; M2-05 informs modern interchange. Platform packages and device/browser validation follow M3-01/02/03. **Estimate:** 8–14 weeks for the initial project workflow, excluding the full coordinated platform matrix.
- **Acceptance:** from a clean checkout, create the game from the template, edit/load its scene, add and resolve an asset, exercise keyboard/controller input, build and package with both build systems, and launch the package. The coordinated release gate additionally requires automated smoke plus real device/browser evidence on every selected target; no target is claimed based on utility-library builds alone.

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
