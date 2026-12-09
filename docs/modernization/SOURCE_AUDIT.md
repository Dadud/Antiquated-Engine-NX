# Source audit

**Date:** 2026-12-08. This is a repository-wide inventory plus focused audit of first-party build, runtime, API, asset, rendering, networking, UI, and platform paths. The repository has about 2,293 tracked files, including vendored code; vendor internals were not line-by-line audited.

## Repository map

| Area | Inventory / role | Notes |
|---|---|---|
| `Pub` | Core CodeUtil, Engine, Interface, Lua, Browser and utility libraries; ~1,540 files | Public headers under `Pub/Include`; project builds in `Pub/Projects`; only DX9 Win32 is live backend. Includes extensive vendored dependencies. |
| `GameCommon` | ~302 files: UIX/UI, audio, physics, HTTP, resources, landscape, particles, platform, voice, web server | Mostly Windows-oriented integration; projects consume these sources individually. |
| `Samples` | 5 built sample projects plus a placeholder/unincluded arcade sample | `Samples.sln` offers `Debug DX9`; output/runtime data depend on `Exe`. |
| `Tools` | ModelConverter and SceneEditor projects, exporter and source-only utilities | TileLandscapeGen, TreeSpriteGen, InteriorMapEditor lack project files. Max exporter test is Python-only. |
| `Tests` | UIX test harness and test assets | No general engine test framework. |
| `Exe` | Runtime data/DLLs | Out of first-party edit scope; required working directory for apps. |
| `Milkdrop` | Forkish visualization code | Root instructions prohibit edits unless explicitly requested; attribution/license provenance needs review. |

## Architecture and boundaries

`CodeUtil` supplies platform/system services and low-level types; `Interface` owns 2D UI; `Engine` handles 3D model/scene and DX9; `GameCommon` provides opt-in systems around these libraries. Public C entry points and integer handles are in `Pub/Include/{CodeUtil,Interface,Engine,Rendering}.h`; C++ instance-based extensions exist in `InterfaceEx`/`EngineEx`. Header layout and numeric values should be treated as persisted ABI. Global state, callbacks, raw pointers, and compile-time platform branches couple modules.

`SceneMap` parses world/scene records and delegates file fetching to `SceneMapGameInterface::FetchElementFile`; its fallback is a TODO. Fetch sequencing advances through callback completion, so loading is effectively serialized. There is no general resource database with lifetime, cancellation, dependency, or cache policy.

## Rendering and assets

`Pub/LibCode/Engine/DirectX` and `Pub/LibCode/Interface/DirectX` contain live D3D9 code. D3D11/TUD11 and OpenGL paths are experimental/partial; no tested cross-platform backend. FX shaders and D3DX-era helpers are tied to legacy SDKs. Normal-map and cascade-shadow code paths/types exist, but upstream issues #1 and #5 remain open; existence does not establish that runtime behavior works. Skeletal support includes BVH and ATM chunks `0x1C–0x1E`, with CPU skinning; issue #7 remains open.

ATM v2 is chunk-based, zlib-compressed, and skips unknown chunk IDs. `ATMFormat.md`, `ModelFiles.cpp`, `Archive.cpp`, and `ModelArchive.cpp` define the key formats/load/cache pathways. Maintain old reads and converter compatibility. No content-addressed cache or documented modern interchange pipeline exists.

## Networking, security, and concurrency

`GameCommon/HTTP/HTTPFetchCurl.cpp` configures connect/overall timeouts and TLS 1.2, but sets `CURLOPT_SSL_VERIFYPEER=0`; hostname verification alone does not authenticate the certificate chain. The curl documentation explicitly warns peer verification off permits MITM: https://curl.se/libcurl/c/CURLOPT_SSL_VERIFYPEER.html. Downloads use fixed-size arrays, one shared easy handle/worker path, mutable globals and `volatile BOOL` handoff; callback processing is pumped from `HTTPUpdate`. File writes do not check short writes, memory responses are capped at ~16 KB, and fixed filename copies need bounds review. See [security](SECURITY.md) and [networking](NETWORKING.md).

The physics layer wraps vendored Bullet 2.84 and includes small fixed-step helpers. Same-build repeatability is plausible for fixed input/order but cross-platform deterministic lockstep is unproven. Audio is BASS/Marmalade oriented. Voice has Opus/SpeexDSP codec/core code but not a complete portable device and transport layer.

## UI and safety defects identified

Focused review of `GameCommon/UIX` and `UIX.md` identified dangling child/focus pointers on delete; user object destructor omission through `void*`; unsafe fixed-size text/format buffers; scrollbar zero denominator; stale wheel target; click-through/callback edge cases; dropdown/modal interaction gaps; and ownership ambiguity where image buttons release caller handles. Prioritize memory safety and bounded inputs before feature growth. Verify each finding with a small regression test before patching.

## Dependencies and versions observed

Header/source versions include curl 7.88.0, zlib 1.2.13, Bullet 2.84, FBX SDK 2015.1.0, JPEG 6a, Lua 5.5.0, Opus 1.5.2 and SpeexDSP 1.2.1. Projects also link prebuilt libraries and runtime DLLs; exact compiler, build flags, provenance, architecture and license are not established for every binary. See [dependencies](DEPENDENCIES.md).

## Platform and build audit

Build definitions are primarily Visual Studio `.sln`/`.vcxproj`; core product baseline is Win32. Some x64 configurations exist but are not yet an official engine baseline. Linux-oriented CodeUtil project files and platform source stubs do not demonstrate a working product. The new first-party CMake root builds Windows and Linux CodeUtil utility targets with smoke tests; parity for other libraries and products remains absent. A validated Windows CI workflow definition is parked under `.github/workflows-disabled/` and currently does not run; Android/iOS app shells and a WebAssembly application target were not found. DirectX headers and D3DX NuGet are required for the current Windows build.

## Open issues snapshot

At audit time GitHub reports 12 open issues: normal mapping, OpenGL, scene management, optimization, cascaded shadows, DX11+, skeletal animation, Bullet vehicle behavior, Milkdrop textures, FFT values, ns-eel replacement, and Milkdrop transitions. Several have partial code. One merged PR (#9) addressed VS2020 build fixes. Links and prioritization are in [backlog](BACKLOG.md).

## Unknowns / audit limits

Missing: shipped games and their build pipelines, player count/load profiles, server deployment and wire protocols, asset corpus/license grants, intended commercial/platform targets, proprietary SDK entitlements, and current user-facing failure reports. Performance, runtime visual correctness, sanitizers, fuzzing, x64, non-Windows, and input/audio hardware paths were not measured. Findings should be reproduced in a focused issue before code changes.
