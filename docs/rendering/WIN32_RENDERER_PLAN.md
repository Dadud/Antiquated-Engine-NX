# Win32 renderer integration plan

## Current boundary

The renderer prototype reuses the engine's native Win32 window. DX12 initializes from an `HWND`; Vulkan creates a `VK_KHR_win32_surface` from the same `HWND` and its `HINSTANCE`. The standalone sample owns the Win32 message loop and uses Windows Imaging Component (WIC) for image decoding. The renderer CMake project is Windows-only and has no SDL dependency.

The live game applications remain Win32/DX9 by default. Opt-in DX12 and Vulkan paths now run in BasicEngine through the Engine model lifecycle and scene adapter; they do not replace `Interface` or `ModelRenderingDX`. Public game interfaces and struct layouts remain unchanged.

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
- BasicEngine has an opt-in Win32 DX12/Vulkan integration (`EnableEngineRenderer=true`) using `EngineRendererLoadedModel` for the actual `ModelLoad` / registration / draw / free sequence. Debug DX9|Win32 with toolset v145 built successfully against a combined x86 backend library; runtime logs confirm handle 0 loaded and the first model frame drew and presented on both backends.
- BasicEngine's opt-in vehicle path registers attached wheel meshes once per unique Engine handle, then draws each wheel instance at its parent ATM attach vertex with the DX9 wheel-mode rotation mapping and model-space render offset. The copied A tractor asset uses wheel mode 6; it registers and draws all four wheel instances on DX12 and Vulkan. Nonzero steering/spin values, turret attachments, LOD selection, and wheel shadows still need runtime coverage.
- BasicEngine's DX12/Vulkan material context now uses the same mode-0 directional light color, ambient factor, and direction as the DX9 scene's `EngineActivateSimpleLight(0, 0, 0xFF404040, {-1, 1, -0.1})`; lighting parity still needs image comparison.
- The sample ATM reader handles all three embedded material texture channels and multiple materials; a repository audit parsed 9 of 10 ATM files and explicitly rejected the skinned asset.
- `inspect-atm` checks sample parsing and WIC decoding without opening a window; a generated three-channel fixture decoded embedded diffuse, normal, and specular data.
- The Win32 renderer sample accepts `atm-file <path>`, and the BasicEngine DX9 parity mode accepts `-parity <path>`, so both can be pointed at the same repository asset. The `atTractor.atm` reader reports 515 vertices, 312 faces, and 3 materials; it has no embedded image maps, so this confirms geometry/material parsing only.
- DX12 and Vulkan sample coverage for ATM geometry, material maps, shadow maps, and legacy blend modes.
- CMake and vcpkg no longer fetch or link SDL3 or SDL3_image.

## Next implementation stages

1. **Production asset bridge — partial.** BasicEngine now exercises `EngineRendererLoadedModel` for the caveman ATM on DX12 and Vulkan. Its WIC callback reads filesystem paths and, when `BASICENGINE_RENDERER_ARCHIVE` is set, a mounted TUA archive. The ATM loader now retains external texture filenames without invoking legacy DX9 texture loading. A Tractor's current ATM has no external image maps, so archive mount is confirmed but archive texture decoding is not yet proven. Validate embedded/external diffuse, alpha, normal, specular, and relief maps against Engine channel and alpha behavior; current integration does not establish that coverage.
2. **Real model coverage — partial.** The opt-in verbose loader build and copied A tractor runs confirmed that `atTractor.atm` loads through the Engine (`handle 0`, 499 vertices, 936 indices, 3 materials, 2 submodels), registers four attached wheel instances, and draws/presents on both DX12 and Vulkan. The apparent loader failure was an off-by-one in BasicEngine's `-parity` command-line parser: it passed the final `y` from `-parity` as the filename. That is fixed. Vehicle visual correctness, nonzero wheel rotation behavior, turret/LOD/collision submodels, keyframes, all nine repository ATM files, multi-channel maps, skinned assets, and archive/external maps remain unverified. A previous desktop capture attempt was invalidated by foreground ownership; no valid atTractor parity measurement exists.
3. **Scene integration — partial.** BasicEngine calls `EngineRendererLoadedModel::Draw` from its frame loop for one model and draws that vehicle's four attached wheel instances. Its basic directional light now matches the DX9 sample light, but the integration still uses an identity root transform, fixed camera, and opaque-only submission. Add arbitrary attached model transforms, multiple top-level model instances, transparency ordering, and shadow parity without changing shipped public interfaces.
4. **2D/UI integration.** Map the existing Interface drawing operations onto `Renderer2DBatch`, then validate clipping, font atlas behavior, blend modes, and ordering in representative screens.
5. **Parity and driver coverage.** Resolve measured DX9 camera/render differences, capture representative scenes, and validate on NVIDIA and Intel hardware. Continue DX12/Vulkan cross-backend image comparisons after each shared feature change. The focused caveman capture's DX12-to-DX9 mean RGB difference is currently 1.08 after a capture-fitted origin correction; model bounds are within 4 pixels horizontally and 1 pixel vertically, while material/geometry differences remain. The current desktop capture method requires foreground ownership; `PrintWindow` returned a uniform white client image for DX12, so reliable automated parity needs GPU readback or Windows Graphics Capture.

## Later additions

After the existing Engine path is represented, consider compute, indirect drawing, additional texture formats, and performance work. Keep Windows/Win32 as the host while those renderer capabilities are developed. A different platform host would be a separate project with its own application, input, audio, and service integration plan.

## Verification limits

Current CMake builds and visual smoke runs establish that the standalone Win32 sample can create both backend devices. A combined x86 DX12+Vulkan build and runtime runs establish the BasicEngine model lifecycle path for the caveman asset on both APIs. They do not establish full Engine rendering compatibility or broad production asset coverage. The focused ATM view produces identical DX12/Vulkan captures on the tested NVIDIA adapter. DX12-to-DX9 mean RGB difference is 1.08 after a capture-fitted origin adjustment; its geometry and material path still differ from the legacy render.

## Workflow improvements

- Configure from the repository root (`cmake -S .`) so the root `project()` and minimum CMake version apply. Pointing CMake directly at `Pub/LibCode/Renderer` produces developer warnings and uses a different configure path.
- Keep one x64 DX12+Vulkan build for standalone visual/cross-backend comparisons and one x86 DX12+Vulkan build for BasicEngine. Use the vcpkg manifest with the matching `x64-windows` or `x86-windows` triplet; do not try to link the x64 renderer library into the Win32 app. A combined x86 configure and backend build now succeeds with the x86 vcpkg triplet; the BasicEngine runtime has drawn and presented the caveman model on DX12 and Vulkan.
- Resolve CMake, DXC, and MSBuild from Visual Studio/vcpkg rather than assuming they are on `PATH`. On this host the tools exist but plain `cmake`/`msbuild` lookup fails; explicit paths work. `Tools/RendererParity/BuildBasicEngineRenderer.ps1` discovers these tools and runs the combined x86 backend, Engine, shader, and BasicEngine builds in order.
- Ignore generated `Objs`, `Pub/Libs` debug outputs, sample debug executables, and CMake build directories. This keeps status and review focused on source changes; current builds otherwise add dozens of untracked artifacts.
- Use the existing parity capture script as the repeatable capture entry point and fail closed when the target window is obscured. Long term, add renderer GPU readback or Windows Graphics Capture so DX12 and DX9 comparisons do not depend on foreground focus.
- Use `BuildBasicEngineRenderer.ps1 -VerboseATMLoader` when a production ATM fails; it enables opt-in Engine loader diagnostics and the integration log captures those messages when `BASICENGINE_RENDERER_CAPTURE_ENGINE_LOG=1`. Chunk tracing is intentionally noisy, so leave it disabled for routine runs. The first investigation found a command-line parsing bug before the ATM decoder; parse the requested path and confirm the `ModelLoad` entry log before inspecting ATM chunks.
- Make each parity run identify its renderer, exact model path, backend result, frame draw/present result, and fresh log file. Truncate the log before every run to avoid confusing stale success/failure lines when comparing quick iterations.
- Use `BuildBasicEngineRenderer.ps1 -PlatformToolset v145 -VerboseATMLoader` as the one-command incremental build for the combined x86 DX12/Vulkan backend, Engine CPU-asset path, and BasicEngine. On this host the full script takes about 9 seconds with CMake configure, while an unchanged BasicEngine link-only build is below one second; avoid running a second standalone app build after the script.
- Set `BASICENGINE_RENDERER_ARCHIVE` in the copied-game launcher when validating TUA support. Confirm both the mount log and a `Read texture from archive` log; mounting alone does not prove lookup, decode, upload, or material binding.
- Run `TestAtractorIntegration.ps1 -TestDirectory <copied RendererTest directory>` after a build. It copies the built sample into the isolated game test directory, runs DX12 and Vulkan, requires Engine ATM geometry, wheel, archive mount, and draw/present log evidence, and stops each process. This replaces manual backend launches and stale-log inspection for this smoke path; it still cannot prove image-map loads or visual correctness.
