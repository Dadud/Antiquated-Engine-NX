# Dependency inventory and policy

## Initial findings

The detailed source-backed findings, linked licensing references, unresolved provenance questions and file hash manifests are in [THIRD_PARTY_INVENTORY.md](THIRD_PARTY_INVENTORY.md), [THIRD_PARTY_BINARY_HASHES.csv](THIRD_PARTY_BINARY_HASHES.csv), [THIRD_PARTY_HEADER_HASHES.csv](THIRD_PARTY_HEADER_HASHES.csv) and the schema-validated [file-level SPDX draft](THIRD_PARTY_SPDX_DRAFT.json). The SPDX draft covers 53 tracked binary files and 875 vendored headers, but does not establish package sources or license clearance. The summary below records the earlier discovery notes; treat any unverified package identity or license statement as provisional.

| Component | Observed version/evidence | Follow-up |
|---|---|---|
| Bullet | Headers identify 2.84 | Vendored; verify license and ABI/build settings; do not mix binary/library versions. |
| Bullet file parser | bParse attribution dates 2006–2010 | Permissive notice is embedded in source; preserve it and reconcile its version with Bullet 2.84. |
| curl | Headers 7.88.0 | Determine exact linked DLL/static lib, TLS backend, CA behavior and build flags. |
| zlib | Header 1.2.13 | Track source and binary provenance. |
| FBX SDK | Header 2015.1.0; runtime DLL in `Exe` | Autodesk license/redistribution and architecture must be verified. |
| libjpeg | JPEG 6a headers | Identify fork and exact license/provenance. |
| Lua | Source 5.5.0 | Root agent guide had stale 5.4.6 reference; corrected. Track integration patch set. |
| Opus | 1.5.2; `COPYING` present | Verify project link matches source and attribution. |
| SpeexDSP | 1.2.1; `COPYING` present | Same; identify exact build flags. |
| Steamworks | SDK headers/libs present | Redistributable only under current Valve terms. |
| tcp4u | Source identifies v3.31 (1998) | LGPL v2 or later notice embedded in source; determine linkage obligations and whether it remains needed. |
| stb_truetype | Header identifies v1.26 | Header declares public domain; retain attribution/security note and inspect local modifications. |
| Blowfish | Local implementation, package/version not identified | License and code provenance remain unknown; trace author/source and usage. |
| BASS / Marmalade / Oculus | References or integration code present | Identify usage, SDK versions, terms and whether still required. |
| Milkdrop / NS-EEL2 | No top-level license file; file-level notices vary | Trace upstream ancestry and inventory individual notices, embedded components and modifications. |
| D3DX | Legacy code expects headers/libs | Build used `Microsoft.DXSDK.D3DX` NuGet 9.29.952.8 locally; deprecated legacy SDK. Microsoft guidance: https://learn.microsoft.com/en-us/windows/win32/direct3d9/d3dx. |

Root `LICENSE` is MIT, but this does not automatically license third-party code, SDK headers, DLLs or binary libraries. The initial inventory is evidence gathering, not release approval: several proprietary SDK artifacts and legacy code components still lack exact source/license provenance. Complete an SPDX or CycloneDX SBOM after these identities are resolved, including source versions, local modifications, licenses/notices, redistribution constraints and artifact hashes before shipping.

## Candidate dependency policy

Prefer maintained, versioned, reproducible dependencies with explicit license and platform support. Vendor only when needed for reproducibility; track upstream commit and patches. Pin hashes/tags, make network fetches opt-in in builds, and avoid silently switching TLS or compression backends. SDL3, bgfx, Sokol, Diligent, Dawn, wgpu-native, ENet, libdatachannel, glTF/KTX and meshoptimizer are candidates only; each needs a compatibility, license and maintenance review before adoption.
