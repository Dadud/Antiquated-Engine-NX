# Rendering backend decision record

## Current state

DX9 Win32 is the only live renderer. DX9 calls, D3DX-era shaders, handles and device globals are spread across Engine and Interface. Existing normal map/shadow issue reports remain open even though partial code exists. Keep the old renderer as the visual reference.

## Candidate comparison

| Option | Strength | Cost / caution | Proposed use |
|---|---|---|---|
| SDL3 | Window/input/audio/platform host; broad known platform list | Not a renderer. Maintainers caution that not all listed targets are tested. | Candidate host service layer. Official platform list: https://wiki.libsdl.org/SDL3/README-platforms. |
| bgfx | BYO-engine abstraction, broad renderer backends, BSD-2-Clause | Own shader/resource model and tooling; migration mappings and backend coverage must be prototyped. | First candidate for a narrow modern renderer prototype. https://github.com/bkaradzic/bgfx |
| Sokol | Minimal standalone C headers, zlib license, low conceptual surface | More hands-on renderer feature work; validate required backend/feature parity and maintenance fit. | Compare for a small engine footprint. https://github.com/floooh/sokol |
| Diligent Engine/Core | Higher-level modern API; broad D3D/Vulkan/GL/WebGPU matrix; Apache-2.0 | Larger C++/CMake surface; current project states Metal backend is commercial; dependency and shader pipeline complexity. | Evaluate if feature-rich rendering outweighs integration cost. https://github.com/DiligentGraphics/DiligentEngine |
| Dawn | Native implementation of WebGPU API; strong browser/native API alignment | Larger dependency/toolchain; native backend matrix and shader compatibility add cost. | Relevant if WebGPU is a first-class API target. https://dawn.googlesource.com/dawn/ |
| wgpu-native | Native WebGPU C API backed by wgpu; browser-like API shape | Rust implementation/build/toolchain and release packaging; measure FFI and target support. | Consider only if Rust dependency is acceptable. https://github.com/gfx-rs/wgpu-native |
| Direct3D 11/12 directly | Native Windows path and tooling | Windows-specific and does not solve the full platform matrix. | Keep as a compatibility/performance comparison, not cross-platform abstraction. |

## Recommendation and prototype

Prototype bgfx first against one representative scene with static mesh, texture, alpha, depth, one directional light/shadow and text/UI overlay. Keep DX9 running alongside. Record draw calls, shader count, resource lifecycle, texture formats, render state, frame timing, binary size, build time, and API compatibility. Prototype Sokol in a small triangle/mesh harness if bgfx overhead is too high. Compare against Diligent if PBR/post-processing/web requirements dominate. No choice is final until the prototype runs on Windows x64 plus Linux x64 and has a credible Web/mobile path.

## Migration seam

Introduce renderer resource handles and capability reporting behind additive C functions. Do not expose third-party renderer types through stable `Pub/Include` APIs. Represent shaders in a versioned source pipeline; preserve legacy FX/DX9 assets for old backend. Create golden image captures and tolerance-based comparison before implementing parity.

## Sources

SDL platform status: https://wiki.libsdl.org/SDL3/README-platforms. bgfx license/backend and BYO-engine design: https://github.com/bkaradzic/bgfx. Sokol overview/license: https://github.com/floooh/sokol. Diligent backend matrix and license caveat: https://github.com/DiligentGraphics/DiligentEngine. Dawn: https://dawn.googlesource.com/dawn/. wgpu-native: https://github.com/gfx-rs/wgpu-native.
