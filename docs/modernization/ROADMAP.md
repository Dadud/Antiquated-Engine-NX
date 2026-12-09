# Roadmap

Effort figures are rough person-weeks for one engineer, excluding unavailable shipped-game owners, external review delays and platform hardware acquisition.

| Phase | Work | Exit criteria | Estimate |
|---|---|---|---:|
| 0: Audit/baseline | Source map, current-host build/test baseline, target/architecture decisions | Evidence, unknowns and acceptance workflow documented | Complete |
| 1: Safety/reproducibility | TLS and HTTP hardening; UIX safety; reproducible Windows build/test; CI and dependency inventory | Legacy DX9 sample remains viable; tests and CI pass; no insecure TLS path | In progress; staged commits on `dev` |
| 2: Contracts and tooling | ABI/ATM fixtures; project/scene manifest; CMake and VS parity; headless tests; warnings/sanitizers | Stable legacy contracts and both builds usable from clean checkouts | 4–8 weeks; Windows/Linux CodeUtil CMake/CTest slices are implemented, broader parity is open |
| 3: Portable services | Platform-neutral file/thread/clock/input contracts; SDL3 host adapters; showcase 3D game workflow | Showcase project can create, build, package and run on target matrix | 6–12 weeks |
| 4: Hybrid renderer | Shared renderer layer plus native backends where required; compare bgfx/Sokol/Diligent and native paths | Measured feature coverage, image parity and migration plan on all targets | 6–10 weeks |
| 5: Asset/network modernization | Bounded async asset service; cache/update design; glTF/KTX prototype; protocol/transport adapters | ATM v2 content remains readable; showcase asset delivery and networking pass gates | 6–12 weeks |
| 6: Coordinated platform release | Windows x64/ARM64, Linux x64/ARM64, SteamOS/handhelds, macOS Intel/Apple Silicon, Android, iOS/iPadOS, WebAssembly WebGPU/WebGL2, headless Windows/Linux | All selected targets meet build, package, automated and device/browser acceptance gates before coordinated release | Multi-quarter; hardware and owners required |
| Separate: AI/MCP tools | Optional developer/world-creator tool broker and provider adapters | Independently approved, sandboxed tools; no dependency in showcase game flow | Schedule separately |

Phases 1 and 2 may run in parallel only after shared interfaces and CI ownership are established. Renderer and asset work share shader/material requirements and should review contracts together. Plan for the full target matrix from the start and coordinate release, while keeping platform-specific evidence and hardware gates explicit. Mobile, browser and Apple targets require named test owners and real devices/browsers before their gates can be claimed. AI/MCP tooling is outside the game creation path and may ship independently.
