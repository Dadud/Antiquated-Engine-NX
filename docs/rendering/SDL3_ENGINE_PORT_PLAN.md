# SDL3 engine port audit and next work

## Audit scope and current state

This is a source audit of the `Dev-render` branch, not a claim that SDL3 has been integrated across the engine. SDL3 is currently used only by `Samples/RendererBackendSample.cpp` and the Vulkan backend in `Pub/LibCode/Interface/Vulkan/VulkanDevice.cpp`. Root CMake builds only `Pub/LibCode/Renderer`; the existing Visual Studio solutions and application entry points remain Win32 based. The existing `PlatformWin32.cpp`, `Interface-Win32.cpp`, DX9 renderer, and BASS audio path are still live.

The renderer sample demonstrates SDL3 window creation, event polling, pixel-size resize notification, Vulkan surface creation, and HWND extraction for DX12. It suspends rendering while minimized or without drawable pixels, then re-queries pixel dimensions and resizes on restore, pixel-size, or display-change events. That is a useful API spike, but it does not establish ownership or event compatibility for the main application.

## Work needed to run the engine on SDL3

### 1. Add an opt-in SDL3 platform host

- Define one owner for SDL initialization, subsystem lifetime, the SDL window, and shutdown. The host must initialize video/events on the main thread and make it explicit which optional subsystems (gamepad, audio, sensors) it starts.
- Preserve existing public `Platform*` and `Interface*` call contracts. Add an SDL3 implementation selected by a new build target/configuration; do not replace or rename the Win32 implementation in place.
- Decide window ownership. The current engine creates the window through `InterfaceInitWindow(title, WNDCLASSEX*, allowResize)` in `Pub/LibCode/Interface/Win32/Interface-Win32.cpp`; the platform host separately owns `WindowsMsgProc` and a `WinMain` loop in `GameCommon/Platform/PlatformWin32.cpp`. SDL-owned windows cannot preserve an application-supplied Win32 class procedure as-is. Either adapt the host to SDL-owned windows and explicitly translate the callbacks the engine needs, or investigate wrapping an externally owned HWND. Validate the Vulkan surface path independently before choosing the latter.
- Keep native handle access explicit. DX12 needs an HWND; Vulkan needs the SDL window/surface route. The renderer seam now tags `RendererDeviceCreateInfo::pNativeWindow` as SDL3 or Win32 HWND and rejects a mismatched tag. Engine/platform ownership and lifetime still need to be connected to this seam.
- Retain a native HWND getter for BASS and other Win32 consumers while adding an SDL-window getter or an opaque native-window accessor for Vulkan. Do not silently change the meaning of `PlatformGetWindowHandle()`.

### 2. Translate events into the engine's existing behavior

The Win32 procedure currently maps `WM_MOUSEMOVE`, left/right button transitions, wheel deltas, key up/down, `WM_CHAR`, focus, resize/maximize/minimize, exit-size-move, and destroy into engine state and callbacks (`GameCommon/Platform/PlatformWin32.cpp::WindowsMsgProc`). An SDL host needs equivalent event translation for:

- mouse motion/buttons/wheel, including coordinate scaling between SDL window coordinates and the engine's client/backbuffer coordinates;
- physical key presses/releases and text input as separate concepts, preserving `SysGetKeyCodeForVirtKey` behavior and text entry/IME composition;
- focus loss and regain, including clearing held input so stuck keys/buttons cannot survive an alt-tab;
- close/quit, resize, pixel-size changes, minimize/restore, maximize, and display changes;
- touch input, replacing the Win32-specific `GetMessageExtraInfo()` touch heuristic with explicit SDL touch events while preserving the engine's delayed release behavior where callers depend on it.

`PlatformUpdateFrame()` currently derives delta from `SysGetMicrosecondTick()`, clamps long frames, updates keyboard-cursor blinking and pending touch releases. The SDL event loop must continue to service all pending events without starving `MainHighFreqUpdate()`, `MainUpdate()`, or `PlatformUpdateFrame()`. Current `WinMain` drains one Win32 message per iteration and runs game updates only when the queue is empty; SDL polling needs deliberate frame/update ordering rather than a mechanical message-loop substitution.

### 3. Make window metrics and presentation consistent

- Preserve the distinction between logical window dimensions and drawable pixel dimensions. The sample already uses `SDL_GetWindowSizeInPixels()` for backend dimensions; keep UI/layout coordinates in the engine's intended units and scale input consistently.
- Handle zero-sized/minimized windows without attempting swapchain recreation at 0x0. Re-query drawable pixels after display/DPI changes and before swapchain resize.
- Recreate swapchain-dependent resources safely after resize, display changes, fullscreen changes, and surface loss. Keep the DX12 and Vulkan resize paths behaviorally aligned.
- Recreate the existing window behaviors: resizable/non-resizable styles, maximize-box preference, moving/resizing, fullscreen monitor selection, cursor visibility/shapes, and focus queries. SDL APIs and semantics differ from Win32; audit each exposed `Platform*` operation rather than assuming a direct rename.

### 4. Integrate the engine build and dependency model

- Add an SDL3 host configuration to CMake or a dedicated CMake application target that compiles the relevant first-party Engine, Interface, GameCommon platform, and CodeUtil sources. The current CMake project builds only the standalone renderer seam/sample.
- Add a matching selectable Visual Studio configuration only after the source set and runtime dependencies are defined. Preserve all existing DX9 project configurations. GameCommon has no standalone project, so each consuming application configuration must select exactly one platform implementation.
- The experimental CMake target gates Vulkan and DX12 sources with `ANTIQUE_ENABLE_VULKAN` and `ANTIQUE_ENABLE_DX12`; DX12 defaults off outside Windows. The vcpkg manifest disables SDL3 default features so SDL audio backends are not pulled into the renderer build, explicitly enables SDL Vulkan support, and selects Linux IBus, udev, Wayland and X11 support. Its Vulkan loader dependency enables Wayland, XCB and Xlib WSI on Linux; those loader features must be present for SDL-created Vulkan windows.
- Define SDL3 linkage/deployment for Windows (including runtime DLL handling if using the dynamic triplet), Vulkan loader/runtime requirements, DX12 system libraries, and non-Windows platform libraries. The root manifest now lists SDL3 with explicit video/input features, `vulkan-loader` with platform WSI features, and `directx-dxc`, but existing `.vcxproj` files do not consume this manifest. Vulkan-free dependency installation still needs an opt-in manifest feature if it becomes a requirement.
- Audit CodeUtil OS services and build assumptions for any new target OS: timers/sleep, filesystem paths, dialogs, clipboard, registry/settings, process launch, sockets, threads, and crash handling. SDL does not replace these engine services automatically.

### 5. Keep audio migration separate from window/input migration

The game audio implementation is BASS (`GameCommon/Audio/AudioBass.cpp`, `MusicPlayerBass.cpp`), not SDL audio. Do not make SDL audio a prerequisite for SDL windowing. If replacing or supplementing BASS is desired, create a separate audio-backend proposal covering decoded PCM formats, streaming music, mixing, device hotplug/default-device changes, pause/focus behavior, and platform packaging. SDL3 audio is stream/device based; it is not a drop-in replacement for BASS's playback and stream APIs.

### 6. Bridge the existing renderer APIs

The old `Interface` API is a broad 2D API (text, fonts, image overlays, rectangles, triangles, texture locking/loading, render/present lifecycle). `InterfaceInstance` is not an abstract graphics-device boundary: `Pub/LibCode/Interface/Common/InterfaceInstance.h` exposes `InitD3D()` and stores `InterfaceInternalsDX*`, while `Pub/LibCode/Interface/DirectX/DX9Device/DX9Device.cpp`, `Pub/LibCode/Interface/DirectX/FontDX.cpp`, and `Pub/LibCode/Interface/DirectX/Console/Overlays.cpp` directly call D3D9 methods. `Pub/LibCode/Engine/DirectX/EngineDX.h` also defines `LPGRAPHICSDEVICE` as a D3D9 device pointer. Therefore a backend selector or a replacement for only the Interface device initialization cannot make legacy rendering work; a new renderer implementation has to own the corresponding drawing/resource paths and replace or isolate these D3D-specific dependencies in an opt-in build.

`Engine.h` exposes 3D models/materials/lights/shadows/render targets. The current backend seam can clear/present and draw a manually created indexed textured triangle; it cannot yet satisfy those existing calls. A real SDL3 application window is not sufficient to run existing games on Vulkan/DX12.

Implement an additive renderer implementation in stages: frame lifecycle and resize; a minimal 2D batched path for Interface primitives/images/text; asset/shader/material mapping for Engine meshes; render targets and post effects; then shadow maps and the less common legacy states. Audit every direct `LPDIRECT3DDEVICE9` consumer and decide whether to route it through the new internal interface, keep it DX9-only, or exclude it from the SDL3/Vulkan/DX12 build. Preserve DX9 as the reference behavior until each feature has parity evidence. Keep new renderer interfaces internal or additive; shipped public layouts and signatures stay unchanged.

The seam now exposes seven independently bound texture slots, including the existing material stage 6 (for example, relief mapping in `Pub/LibCode/Engine/ModelMaterialData.cpp`). DX12 uses one root descriptor table and sampler per slot. Vulkan snapshots the selected textures and uniform buffer into one descriptor set per draw, then reuses the set pool only after that frame's fence completes; this avoids requiring more than one bound descriptor set. The Vulkan CMake build/sample and Vulkan/DXIL 2D shader compilation are verified; DX12 device build/runtime and cross-backend parity remain open.

## Recommended sequence

1. **SDL3 host spike using the existing engine loop contracts.** Build a small opt-in Windows executable that owns an SDL window, translates close/focus/resize/mouse/key/text/touch events into the existing engine-facing calls, and calls the existing update timing functions. Keep Win32 hosting and DX9 untouched. Decide and document SDL window ownership and native-handle lifetime. The renderer seam's native-window type is now tagged; host ownership and lifecycle are still unimplemented.
2. **Add an opt-in renderer boundary to Interface.** The internal `Renderer2DBatch` now provides ordered colored/textured quads, consecutive texture/blend grouping, clipping, opaque/alpha/additive draws, and caller-described glyph runs. It is not wired into `InterfaceInstance` or the legacy overlay/font/texture calls. Define the call adapter without assuming `InterfaceInstance` can just swap `InterfaceInternalsDX` for a generic object: DX9 code directly invokes COM methods across several modules.
3. **Complete and connect the SDL3/Vulkan/DX12 Interface 2D path.** `Renderer2DBatch` handles quads, gradient triangles, one-pixel gradient lines, and byte-indexed glyph runs using caller-provided atlas metrics. The Vulkan sample exercises these primitives and a procedural `2D` glyph atlas. Next expose or rebuild the legacy bitmap/TrueType atlas pixels as generic RGBA8 textures, route existing Interface overlay/image/font submissions through an opt-in adapter, and compare representative calls against DX9. The generic glyph API does not provide font loading, kerning, UTF-8 decoding, or FontSystem parity. DXIL shader compilation is verified, but DX12 device build/runtime and visual parity are not.
4. **Add an opt-in full SDL3 application build configuration.** Compile/link the SDL host, new Interface path, and Engine sources which no longer require D3D9 against first-party Engine, Interface, GameCommon, and CodeUtil; preserve a separate DX9 target/configuration. Inventory existing public raw D3D consumers before including them.
5. **Implement Engine 3D parity.** Vertex formats, uniform/constant buffers, descriptor/resource binding, at least seven legacy texture stages (including slot 6), multiple samplers, depth/stencil, render targets, shader/material mapping, mesh formats, and shadow maps. Port by capability groups and preserve older game asset/shader conventions.
6. **Add non-Windows platform support deliberately.** Select and validate target OSes, then port CodeUtil services and packaging. SDL abstracts input/window/audio devices; it does not remove all platform-specific engine code.
7. **Decide audio separately.** Keep BASS, or approve a separately scoped SDL3 audio backend with streaming and mixing parity.

## Parked SDL3 work and next renderer additions

The SDL3 host, platform services, and legacy renderer bridge are separate workstreams from completing the low-level Vulkan/DX12 renderer seam. Keep them parked until the renderer seam has the resource and pass behavior required by the first consumer. The audit above remains the source of truth for the whole-engine SDL3 port; this section narrows the next renderer work.

### Offscreen color/depth targets (implemented; Vulkan smoke verified, DX12 verification pending)

`RENDERER_CAPABILITY_RENDER_TARGETS` and `RENDERER_CAPABILITY_SAMPLEABLE_DEPTH` are available when the relevant backend paths are initialized. The internal API has paired color/depth and depth-only target creation, matching color and depth-only pipeline modes, target selection, and depth-attachment binding. DX12 implements RGBA8 color targets and typeless R32 depth attachments, explicit depth-write/shader-read transitions, and depth sampling after switching away. Vulkan implements format-compatible paired/depth-only targets, read-only depth layouts for sampling, and render-pass switching that preserves the window image for compositing. Both backends reject feedback from the active target. Destroying a target waits for GPU use and invalidates its handle.

Backend completion criteria:

- DX12 allocates target RTV/DSV/SRV descriptors without overlapping swapchain or color-texture descriptors, creates sampleable color/depth resources, transitions both attachments between write and shader-read states, and restores the swapchain viewport/scissor and depth attachment when switching back.
- Vulkan creates format-compatible sampleable color/depth images and framebuffers, transitions target attachments to shader-read layouts when leaving them, and preserves the current window color when returning from an offscreen pass. Its clear, load, and target render passes remain compatible with the existing graphics pipelines.
- Both backends reject target creation at zero or unsupported dimensions, reject invalid/stale/backend-mismatched handles, clip scissor rectangles to the selected target dimensions, and report the render-target capability only after the path is implemented.
- The sample now renders an occluder into a depth-only target, switches back to the surface, compares receiver depth against the sampled map, then presents a PCF shadow result. This exercises the target transitions needed by a basic shadow pass. Vulkan build and software runtime smoke are verified; DX12 build/runtime and cross-backend parity are still required.

### Texture sampling (implemented; Vulkan smoke verified, DX12 verification pending)

Per-slot sampler state supports point or linear filtering and wrap or clamp addressing. The sample binds the same image with point/clamp in one slot and linear/wrap in another. DX12 uses four prebuilt shader-visible samplers; Vulkan selects from four sampler objects when it snapshots each draw's descriptor set. RGBA8 textures can opt into a requested mip count; a shared CPU box filter builds the chain from level zero on creation and every full-image update, and the sampled image view/SRV exposes the levels. A zero mip count preserves one-level behavior. Mipmap generation is not gamma-correct and compressed formats are not supported. Upload/update and destruction synchronization stay governed by the existing outside-frame resource rules.

### Initial batched 2D submission

`Pub/LibCode/Renderer/Renderer2DBatch.h` defines an internal helper for up to 16,384 ordered primitives per renderer frame, including colored/textured quads, gradient triangles, gradient one-pixel lines, and glyph runs. Glyph runs take a caller-owned texture atlas plus a 256-entry byte-to-metrics table; positions are baseline-relative and support scale, line breaks, and tabs. The sample uses a procedural atlas for `2D`. The batch groups only consecutive items with the same texture, topology, and blend mode, uses RGBA8 vertex colors and linear/clamp texture sampling, and applies the caller's target-local scissor and current drawable dimensions. It writes the complete dynamic vertex buffer once before issuing group draws, so later group updates cannot overwrite data referenced by earlier draws in the same frame. The helper is in the Interface Visual Studio project and CMake renderer target, but legacy `InterfaceInstance`, font atlas creation, and texture loading/update calls are not routed through it yet. The generic path has no font rasterizer, kerning, UTF-8 decoding, or legacy fallback-font behavior. The CMake shader target emits DXIL artifacts even when the DX12 device backend is disabled, allowing the shader path to be verified on Linux.

### Shadow map sample (implemented; Vulkan smoke verified, DX12 verification pending)

The sample uses a first draw with a depth-only pipeline and target to write an offset occluder, then a second draw samples a 3×3 neighborhood and compares light-space receiver depth with a small bias. Shared shader helpers in `Samples/RendererShadowSampling.hlsli` centralize backend clip-to-shadow UV conversion, normalized atlas-region mapping, tile-bounded PCF taps and biased depth comparison. The sample uses the full-target region; cascade/spot atlas layout is not yet fed from Engine state. This is a basic PCF shadow demonstration; it does not provide cascades or the legacy Engine shadow/material integration.

Next renderer additions, before claiming Engine shadow parity:

1. Verify surface-compatible and R32F target creation, pipeline compatibility rejection and scalar sampling on DX12 and Vulkan. The sample now renders a scalar light depth into an R32F target and samples it alongside the depth attachment; the Vulkan path has build/smoke evidence, while DX12 needs its Windows build/runtime check.
2. Add explicit target-local viewport control for atlas tiles and split-screen passes, alongside the existing scissor API. This is now implemented on both backends; viewports must be non-empty and fit within the active surface or target.
3. Add reusable light-space transforms, bias, PCF filtering and atlas coordinate mapping to the sample helpers. The current shared helpers now provide clip-to-UV conversion, atlas mapping, tile-bounded PCF taps and biased depth comparison; validate the shader layouts and clip conventions on both backends.
4. Build the internal Engine adapter only after the replacement mesh/material draw path can submit Engine casters. Keep the shipped `Engine.h` interface and layouts unchanged.
5. Build and run the renderer sample on both backends before promoting this prototype to a supported renderer path.

Target-region clear is now part of the internal seam. While the matching target is active, both backends clip the requested rectangle to the target and clear its color (if present) and depth attachments without leaving the render pass. The sample exercises this operation on its depth-only shadow target. Surface-compatible and R32F color targets are now selectable, with matching pipeline formats and scalar sampling; the sample checks the advertised R32F capability and falls back to sampling the depth attachment when R32F is unavailable. Both backends require R32F 2D texture and color-attachment support for this capability, which is enough for point sampling. Vulkan checks linear-filter support separately when requested; D3D12 uses its `SHADER_SAMPLE` format flag to distinguish filtered sampling from the documented point-only fallback. The Vulkan build and a short Mesa llvmpipe smoke run are verified; DX12 build/runtime and cross-backend parity are pending.

#### Legacy shadow behavior the adapter must preserve

`Pub/LibCode/Engine/DirectX/ShadowMapDX.cpp` is the authoritative DX9 implementation. The scene path uses an orthographic light view, configurable near/far planes and view scale, optional texel snapping, and an opt-in two-view atlas. Cascaded rendering changes the caster transform and atlas placement, sends cascade metadata to receiver materials, and runs the caster path with existing mesh/material shaders (including alpha-tested diffuse textures). Its public calls bracket the pass, select a cascade, expose the light view-projection for culling, and return shadow strength separately. Engine matrices use row-vector multiplication (`world * matrix`); the current sample shaders use column-vector multiplication (`matrix * position`). The adapter must confirm the row/column packing behavior through the DXIL and SPIR-V shader layouts before deciding whether to transpose on upload or change multiplication order. It must separately account for backend clip depth and viewport orientation.

The spot path is separate: up to four perspective light views occupy horizontal tiles, each begin clears only its tile, and the caster material writes linear depth into a `D3DFMT_R32F` color target. It changes the Engine camera for culling and restores camera, shaders, render target and shadow-pass state at the end. The seam now has region clears and selectable surface-compatible/R32F color targets, but has no Engine mesh/material submission path or pass-state adapter. The R32F target capability is reported when the device supports sampled color output in that format. Therefore the existing `EngineSceneShadows*` and `EngineSpotShadows*` calls cannot be backed by the sample seam yet.

### After the seam: SDL3 application and legacy rendering

With low-level targets and a sample PCF shadow pass implemented, the SDL3 host spike and Interface 2D path are the next integration workstreams in the order above. Do not treat this renderer milestone as whole-engine SDL3 support: platform event translation, engine build selection, direct D3D9 call sites, Engine mesh/material parity and shadow integration, and CodeUtil OS services remain separate planned work.

## SDL3 API references

- [SDL3 migration guide](https://wiki.libsdl.org/SDL3/README-migration): SDL3 API and lifecycle changes, including event, window, and audio migration notes.
- [HLSL matrix ordering](https://learn.microsoft.com/windows/win32/direct3dhlsl/dx-graphics-hlsl-per-component-math): default column-major constant-buffer packing and vector/matrix multiply order; relevant when mapping `D3DMATRIX` values into the DXIL and SPIR-V paths.
- [D3D12 format support](https://learn.microsoft.com/windows/win32/api/d3d12/ne-d3d12-d3d12_format_support1): `TEXTURE2D` and `RENDER_TARGET` checks used to advertise R32F targets; D3D12 documents point-only sampling when `SHADER_SAMPLE` is absent.
- [SDL_InitFlags](https://wiki.libsdl.org/SDL3/SDL_InitFlags): subsystem flags and main-thread requirement for video initialization.
- [SDL_GetWindowSizeInPixels](https://wiki.libsdl.org/SDL3/SDL_GetWindowSizeInPixels): drawable pixel-size query for high-DPI rendering.
- [SDL_GetWindowProperties](https://wiki.libsdl.org/SDL3/SDL_GetWindowProperties): platform-native window properties used by the DX12 sample bridge.
- [SDL_OpenAudioDeviceStream](https://wiki.libsdl.org/SDL3/SDL_OpenAudioDeviceStream): optional SDL3 stream-based audio path if audio migration is separately selected.

## Current blockers to calling the SDL3 port complete

- No SDL3 implementation of `Platform.h`, no SDL3 event translation for engine input, no SDL3-owned application loop, and no build target for Engine/Interface/GameCommon on SDL3.
- No old Interface/Engine rendering adapter; `Renderer2DBatch` is reusable groundwork but does not consume legacy Interface calls. The standalone sample exercises indexed draws, offscreen color/depth targets, regional clears, target-local viewports, texture/sampler selection, ordered quads/triangles/lines/glyph runs with opaque/alpha/additive blending, and a PCF shadow pass with optional R32F scalar output. Pipeline changes invalidate tracked resource bindings, so each sample pass explicitly rebinds its vertex, uniform, and texture resources.
- The seam now binds up to seven textures per draw and one uniform buffer (`b1` on DX12, set 0/binding 7 on Vulkan), limited to 64 KiB. Dynamic vertex, index, and uniform buffers have one writable copy per in-flight frame; frame-local updates/maps use the active copy, and outside-frame updates refresh all copies safely. RGBA8 textures support full-image updates outside an active render frame at their original dimensions, with optional CPU-generated mip chains regenerated on each update. Scissor rectangles clip to the active surface or target on both backends. Both backends support offscreen color/depth targets, sampling of each after switching away, and feedback rejection. Per-slot samplers support point/linear filtering and wrap/clamp addressing. Vulkan records a descriptor set snapshot per draw and recycles pools after the frame fence. The seam still lacks compute and reusable Engine shadow integration.
- Vulkan is verified on Ubuntu 24.04 under WSL: the x64-linux vcpkg manifest resolves, CMake configures, all C++ targets and five DXC SPIR-V shader stages build, and the sample's shadow pass and 2D quad batch render on Mesa llvmpipe through WSLg. All five renderer shaders also compile to DXIL with DXC on Linux, but DX12 still needs a Windows SDK/MSBuild device build and runtime check. Cross-backend output parity remains unverified. The vcpkg manifest explicitly enables the Linux Vulkan loader's XCB, Xlib and Wayland WSI; without those features the SDL Vulkan window cannot be created.
