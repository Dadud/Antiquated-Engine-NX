# Win32 renderer integration plan

## Current boundary

The renderer prototype reuses the engine's native Win32 window. DX12 initializes from an `HWND`; Vulkan creates a `VK_KHR_win32_surface` from the same `HWND` and its `HINSTANCE`. The standalone sample owns the Win32 message loop and uses Windows Imaging Component (WIC) for image decoding. The renderer CMake project is Windows-only and has no SDL dependency.

The live engine remains the existing Win32/DX9 application. The DX12 and Vulkan backends are internal prototypes and are not wired into `Interface` or `ModelRenderingDX`. Public game interfaces and struct layouts remain unchanged.

## Work completed

- Internal backend seam for Win32 window initialization and DX12/Vulkan device lifetime.
- Win32 sample host, resize/minimize handling, and WIC RGBA8 image decoder.
- Static/dynamic buffers, textures, shader pipelines, depth targets, offscreen color targets, and the renderer 2D batch.
- Engine mesh/model snapshot wrappers and the opt-in basic material provider.
- Reusable Engine WIC decoder with an application file/archive callback; the standalone sample uses it.
- Existing `EngineRendererRetainCPUAssets=true` MSBuild opt-in for retaining encoded ATM texture bytes.
- `EngineRendererATMAssetBridge` now coordinates model registration, material texture prewarming, invalidation, and shutdown ordering.
- `EngineRendererSceneAdapter` registers Engine model snapshots and draws them in caller order; the standalone sample now exercises this adapter.
- The ATM asset bridge and scene adapter accept `ModelLoad` handles directly, validate the currently loaded mesh slot, and no longer require applications to index the Engine's `maxModelRenderData` table. Applications still own registration/unregistration timing and draw ordering.
- `EngineRendererLoadedModel` now provides the opt-in lifecycle sequence: `ModelLoad`, bridge registration/prewarm, scene-adapter registration, caller-ordered draws, adapter/cache unregister, then `ModelFree`. Loading/freeing is required while the backend frame is closed.
- Typical application order is backend and shader setup, decoder/asset bridge, material provider, scene adapter, then `EngineRendererLoadedModel`; teardown reverses that order so the model wrapper frees while its adapters are still alive.
- The sample ATM reader handles all three embedded material texture channels and multiple materials; a repository audit parsed 9 of 10 ATM files and explicitly rejected the skinned asset.
- `inspect-atm` checks sample parsing and WIC decoding without opening a window; a generated three-channel fixture decoded embedded diffuse, normal, and specular data.
- The Win32 renderer sample accepts `atm-file <path>`, and the BasicEngine DX9 parity mode accepts `-parity <path>`, so both can be pointed at the same repository asset. The `atTractor.atm` reader reports 515 vertices, 312 faces, and 3 materials; it has no embedded image maps, so this confirms geometry/material parsing only.
- DX12 and Vulkan sample coverage for ATM geometry, material maps, shadow maps, and legacy blend modes.
- CMake and vcpkg no longer fetch or link SDL3 or SDL3_image.

## Next implementation stages

1. **Production asset bridge.** Use `EngineRendererLoadedModel` from an opt-in Win32 app lifecycle: initialize after the backend, load models through the wrapper, and shut it down while the frame is closed. Enable `EngineRendererRetainCPUAssets` in that target, install its file/archive resolver, and verify embedded and external diffuse, alpha, normal, specular, and relief maps against the Engine texture manager's channel and alpha behavior.
2. **Real model coverage.** Render and compare the nine statically parsed repository ATM files using the shared file-path parity mode, then add supported keyframe animation and verify multi-channel embedded maps with fixtures. Keep the parser sample-only until production compatibility is demonstrated; the skinned asset and external/archive map behavior remain outside this reader. The first attempted atTractor DX12/DX9 capture was rejected because another window took foreground, so it produced no parity measurement.
3. **Scene integration.** Exercise `EngineRendererLoadedModel::Draw` in an opt-in application frame loop, then match transform, lighting, transparency ordering, and shadow behavior against the DX9 path without changing shipped public interfaces.
4. **2D/UI integration.** Map the existing Interface drawing operations onto `Renderer2DBatch`, then validate clipping, font atlas behavior, blend modes, and ordering in representative screens.
5. **Parity and driver coverage.** Resolve measured DX9 camera/render differences, capture representative scenes, and validate on NVIDIA and Intel hardware. Continue DX12/Vulkan cross-backend image comparisons after each shared feature change. The focused caveman capture's DX12-to-DX9 mean RGB difference is currently 1.08 after a capture-fitted origin correction; model bounds are within 4 pixels horizontally and 1 pixel vertically, while material/geometry differences remain. The current desktop capture method requires foreground ownership; `PrintWindow` returned a uniform white client image for DX12, so reliable automated parity needs GPU readback or Windows Graphics Capture.

## Later additions

After the existing Engine path is represented, consider compute, indirect drawing, additional texture formats, and performance work. Keep Windows/Win32 as the host while those renderer capabilities are developed. A different platform host would be a separate project with its own application, input, audio, and service integration plan.

## Verification limits

Current CMake builds and visual smoke runs establish that the standalone Win32 sample can create both backend devices. They do not establish full Engine rendering compatibility or production asset coverage. The focused ATM view produces identical DX12/Vulkan captures on the tested NVIDIA adapter. DX12-to-DX9 mean RGB difference is 1.08 after a capture-fitted origin adjustment; its geometry and material path still differ from the legacy render.
