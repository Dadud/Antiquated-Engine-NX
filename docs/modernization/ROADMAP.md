# Roadmap

Effort figures are rough person-weeks for one engineer, excluding unavailable shipped-game owners, external review delays and platform hardware acquisition.

| Phase | Work | Exit criteria | Estimate |
|---|---|---|---:|
| 0: Audit/baseline | This document set; build and existing tests | Facts, unknowns, baseline reproducible | Complete |
| 1: Safety/reproducibility | TLS verification; HTTP bounds; UIX memory-safety fixes; CI baseline, dependency/SBOM inventory | Clean Windows build/test CI; regression tests; no insecure TLS path | 3–6 weeks |
| 2: Contracts and tooling | ABI/ATM golden fixtures; root CMake alternate build; headless tests; warnings/sanitizers | Legacy and new builds coexist; stable format contract | 4–8 weeks |
| 3: Portable services | Platform-neutral file/thread/clock/input contracts; SDL3 Win/Linux host pilot | DX9 still runs; Linux x64 smoke app and automated test | 6–12 weeks |
| 4: Renderer prototype | renderer seam; compare bgfx/Sokol/Diligent; Linux/Windows representative scene | measured backend decision, image parity and compatibility plan | 6–10 weeks |
| 5: Asset/network modernization | async bounded asset service; glTF/KTX prototype; protocol/transport adapters | old content loads, new importer measured, TLS/network tests pass | 6–12 weeks |
| 6: Broader ports and AI tools | ARM64/macOS/mobile/Web, headless target; optional MCP/provider adapters | each platform separately passes support gates | Multi-quarter; prioritize from confirmed demand |

Phases 1 and 2 may run in parallel only after shared interfaces and CI ownership are established. Renderer and asset work share shader/material requirements and should review contracts together. Mobile/Web should begin only when a named product owner confirms target features and test hardware.
