# Dependency inventory and policy

## Observed components

| Component | Observed version/evidence | Follow-up |
|---|---|---|
| Bullet | Headers identify 2.84 | Vendored; verify license and ABI/build settings; do not mix binary/library versions. |
| curl | Headers 7.88.0 | Determine exact linked DLL/static lib, TLS backend, CA behavior and build flags. |
| zlib | Header 1.2.13 | Track source and binary provenance. |
| FBX SDK | Header 2015.1.0; runtime DLL in `Exe` | Autodesk license/redistribution and architecture must be verified. |
| libjpeg | JPEG 6a headers | Identify fork and exact license/provenance. |
| Lua | Source 5.5.0 | Root agent guide had stale 5.4.6 reference; corrected. Track integration patch set. |
| Opus | 1.5.2; `COPYING` present | Verify project link matches source and attribution. |
| SpeexDSP | 1.2.1; `COPYING` present | Same; identify exact build flags. |
| Steamworks | SDK headers/libs present | Redistributable only under current Valve terms. |
| BASS / Marmalade / Oculus | References or integration code present | Identify usage, SDK versions, terms and whether still required. |
| Milkdrop | Forkish subtree, attribution TODO in README | Establish upstream ancestry, notices, source license and modifications. |
| D3DX | Legacy code expects headers/libs | Build used `Microsoft.DXSDK.D3DX` NuGet 9.29.952.8 locally; deprecated legacy SDK. Microsoft guidance: https://learn.microsoft.com/en-us/windows/win32/direct3d9/d3dx. |

Root `LICENSE` is MIT, but this does not automatically license third-party code, SDK headers, DLLs or binary libraries. Create SPDX/SBOM inventory with source, version, local modifications, license file, redistribution constraints and binary hashes before shipping.

## Candidate dependency policy

Prefer maintained, versioned, reproducible dependencies with explicit license and platform support. Vendor only when needed for reproducibility; track upstream commit and patches. Pin hashes/tags, make network fetches opt-in in builds, and avoid silently switching TLS or compression backends. SDL3, bgfx, Sokol, Diligent, Dawn, wgpu-native, ENet, libdatachannel, glTF/KTX and meshoptimizer are candidates only; each needs a compatibility, license and maintenance review before adoption.
