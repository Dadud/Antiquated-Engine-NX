# Rendering backend decision record

## Current state

DX9 Win32 is the only live renderer. DX9 calls, D3DX-era shaders, handles and device globals are spread across Engine and Interface. Existing normal map/shadow issue reports remain open even though partial code exists. Keep the old renderer as the visual reference.

## Representative scene contract

The existing `02_BasicEngine` sample loads `Data/Samples/caveman1.atm`, applies a fixed camera and simple directional light, and renders the model with its walk animation. `Tests/UIXTests/Source/UIXTests_Renderer.cpp` captures this production ATM v1 scene as `Renderer_ATMV1CavemanScene`. That fixture is the legacy visual regression anchor; it does not exercise an authored game scene, runtime input, packaging, transparency, shadows, or the new renderer.

The shared renderer prototype must add a small project-authored scene that exercises the showcase workflow without changing the ATM golden: low-poly ground and props, one animated character, a readable texture, alpha-tested or translucent detail, depth, one directional light and shadow, and a compact text HUD. The same scene should be created from the project template, accept keyboard and controller movement, load its scene/assets through the project format while retaining an ATM v2 compatibility asset, and run from the packaged output. Renderer comparison should report feature gaps individually instead of treating the legacy golden as proof of new-backend parity.

## Candidate comparison

| Option | Relevant documented coverage | Cost / caution | Proposed use |
|---|---|---|---|
| SDL3 | Host, input and audio layers; known to work on Windows, Linux, macOS, Android, iOS, Emscripten and SteamOS | Not a renderer. SDL maintainers explicitly say they do not test every listed platform. | Candidate platform service layer; validate ARM64, browser and device behavior in our matrix. https://wiki.libsdl.org/SDL3/README-platforms |
| bgfx | BYO-engine library; D3D11/12, Metal, GL/GLES, Vulkan, WebGL 2 and WebGPU through Dawn Native; Windows, Linux, macOS, iOS/iPadOS, Android and Wasm/Emscripten | Own shader/resource model and tooling. The documented WebGPU renderer is Dawn Native only, so browser WebGPU is not established by the platform list. | First native/desktop/mobile prototype; pair with a separate browser WebGPU proof before choosing it as the shared layer. BSD-2-Clause. https://github.com/bkaradzic/bgfx |
| Sokol | Small C headers; `sokol_gfx` documents D3D11, Metal, GL/GLES/WebGL2 and WebGPU; `sokol_app` documents Win32, macOS, Linux X11, iOS, WASM and Android | Deliberately low-level; graphics wrapper does not create windows/contexts or translate shader dialects. The app wrapper's documented API list omits WebGPU, so browser WebGPU integration needs a direct proof. | Small-footprint prototype and comparison; not assumed to cover every target without host work. Zlib license. https://github.com/floooh/sokol |
| Diligent Engine/Core | D3D11/12, GL/GLES, Vulkan, WebGPU; its matrix lists Web with WebGL and WebGPU and native mobile/desktop paths | Larger C++/CMake and shader pipeline. Metal backend is available only under a commercial license; Apple targets would need that agreement or validated alternative APIs such as Vulkan portability. | Strong browser WebGPU/WebGL comparison candidate; resolve Apple licensing/API path before selection. Apache-2.0 core/engine, with backend caveat. https://github.com/DiligentGraphics/DiligentEngine |
| Dawn | Native WebGPU implementation with strong API alignment to browser WebGPU | Native dependency/build footprint; browser builds still use the browser's WebGPU API, and the engine integration/target matrix needs a working proof. | Consider as a WebGPU backend component if the chosen shared renderer does not cover browser WebGPU. https://dawn.googlesource.com/dawn/ |
| wgpu-native | Native WebGPU C API over Rust `wgpu-core`; prebuilt artifacts are published for desktop and mobile targets | Rust toolchain and transitive packaging footprint; native library is not itself the browser WebGPU implementation. Verify exact architecture, driver and license bundle. | Native API comparison only; does not close the browser target by itself. https://github.com/gfx-rs/wgpu-native |
| Direct3D 11/12 directly | Native Windows path and tooling | Windows-specific and does not solve the full platform matrix. | Keep as a Windows backend/performance comparison, not the shared abstraction. |

The user-selected strategy is hybrid: prefer one shared renderer layer where it satisfies the required feature set, then use native backends for measured gaps. Platform lists above are vendor-documented claims, not project support evidence. ARM64 variants, SteamOS handhelds, browser WebGPU and WebGL fallback, device lifecycle, packaging, visual parity and driver support still need project-owned builds and runtime tests.

## Recommendation and prototype

Prototype bgfx and Diligent against the same representative scene before selecting the shared layer. bgfx is the leading BYO-engine candidate for native desktop/mobile plus WebGL 2; Diligent is the leading candidate to test for browser WebGPU and WebGL 2, subject to resolving the Apple Metal constraint. Include Sokol if its small footprint proves useful, but first demonstrate browser WebGPU initialization through the chosen host. Keep DX9 running alongside. Record draw calls, shader count, resource lifecycle, texture formats, render state, frame timing, binary size, build time, and API compatibility. Test the same scene on Windows x64, Linux x64, a browser WebGPU path and WebGL 2 fallback. No choice is final until API coverage, licenses, build integration, visual output and a credible route through the full selected target matrix are evidenced.

## Migration seam

Introduce renderer resource handles and capability reporting behind additive C functions. Do not expose third-party renderer types through stable `Pub/Include` APIs. Represent shaders in a versioned source pipeline; preserve legacy FX/DX9 assets for old backend. Create golden image captures and tolerance-based comparison before implementing parity.

## Source links checked 2026-12-08

SDL platform status: https://wiki.libsdl.org/SDL3/README-platforms. bgfx backend/platform matrix and design: https://github.com/bkaradzic/bgfx/blob/master/docs/overview.rst. Sokol API and host coverage: https://github.com/floooh/sokol. Diligent backend matrix and Metal caveat: https://github.com/DiligentGraphics/DiligentEngine. Dawn: https://dawn.googlesource.com/dawn/. wgpu-native API, toolchain and releases: https://github.com/gfx-rs/wgpu-native.
