Architecture & Codebase Map
---------------------------

Working notes on how the Antiquated codebase fits together. Covers Pub, GameCommon, Samples and Tools.
3rdParty, Exe and Milkdrop are out of scope here (treat them as vendored / external code).

All paths are relative to the repo root. (The docs in Pub\ say `D:\GameDev\Antiquated`, the author's checkout;
yours may be somewhere else.)


Layering
--------

    Application (game / Sample / Tool)                 -> builds an .exe into Exe\ (or Tools\Exe, Samples\..\Exe)
        |
        +-- GameCommon\<Module>\*.cpp                   -> compiled directly INTO the app project (no .lib)
        |
        +-- Pub libs (static .lib, linked)              -> Pub\Libs\*.lib
              Engine     (3D, ATM models, DX9)          depends on CodeUtil, Interface
              Interface  (2D, window + D3D device)      depends on CodeUtil
              CodeUtil   (platform layer, strings, files, archives, profiling)
              Browser    (tiny HTML renderer "NoddyBrowser" -> UniversalBrowser.lib; rarely used)
              Lua, Bullet (LinearMath/BulletCollision/BulletDynamics) - vendored, built from Pub\Libraries.sln
              Opus, SpeexDsp (Pub\LibCode\Opus, SpeexDsp; headers Pub\Include\opus, speex) - vendored C libs in
                             Pub\Libraries.sln, used only by GameCommon\Voice (Voice\Voice.md)

Rules of thumb:
- Lower layers never include higher ones. CodeUtil knows nothing of Interface; Interface knows nothing of Engine
  (exception: Interface.h forward-declares a few things and Engine.h forward-declares `InterfaceInstance`).
- GameCommon modules depend on Pub, and sometimes on each other (e.g. EntitySystem -> Physics, UIX -> Interface).
- Apps tie everything together and own `WinMain` (directly, or via GameCommon\Platform).


Public headers (Pub\Include)
----------------------------

Applications add `Pub\Include` to their include path and include headers with angle brackets or quotes
(both are used; see CodingStandards.md).

| Header           | Purpose |
|------------------|---------|
| StdWinInclude.h  | Pulls in `<windows.h>` (WIN32_LEAN_AND_MEAN) + mmsystem. **Must be included before StandardDef.h** in any file that needs real Win32 types. |
| StandardDef.h    | The "everything" base header. Re-declares a minimal subset of windows.h types (BOOL, DWORD, BYTE, RECT, HWND...) when windows.h was *not* included, plus project types (`uint32`, `u64`, `ushort`, `uchar`, `byte`, `VECT`, `ENGINEQUATERNION`, `ENGINEMATRIX`), constants (`NOTFOUND`=-1, `PI`, `A90` etc), `SAFE_DELETE/SAFE_RELEASE/SAFE_FREE`, `DEGTORAD`. Includes CodeUtil.h and System.h. |
| CodeUtil.h       | String helpers (`tinstricmp`, `SplitStringSep`, `ScriptGetNextLine`...), colour helpers (`COLOUR`, `GetBlendedCol`), `FRand/RandInt/FClamp`, archive mount/extract. |
| System.h         | Platform abstraction: `SysDebugPrint`, `SysPanicIf`, time/tick (`SysGetTick`, `SysGetFrameDelta`), keyboard (`KEY_*`, `SysCheckKeyState`), files (`SysFileOpen`, `SysFileAllocateAndLoad`...), dialogs, threads, profiling (`SysProfileStartEvent`). One implementation per platform in Pub\LibCode\CodeUtil\Sys*.c/.cpp. |
| Interface.h      | 2D API: window/device init, frame loop, rects/lines/text, textures, textured overlays, images, fonts (bitmap, or TrueType via `InterfaceFontLoadTrueType`, opt-in). C linkage. |
| InterfaceEx.h    | Interface.h + `InterfaceInstance` class (multi-window / multi-device). |
| Engine.h         | 3D API: render state, shaders (.fx), shadows, textures, render targets, camera, lights, collision, vertex/index buffers, materials. C linkage, plus C++ callback interfaces `EngineGameInterface`, `SceneMapGameInterface`. |
| EngineEx.h       | Engine.h + `EngineInstance`. |
| EngineMaths.h    | Vector/matrix/quaternion C functions on `VECT` / `ENGINEMATRIX`. |
| Rendering.h      | ATM model API: `ModelLoad`, `ModelRender`, `ModelFree`, animation, sub-models, materials (handles are `int`). |
| UnivSocket.h, UnivObfuscation.h | Small legacy networking / obfuscation helpers from The Universal. |

Everything else in Pub\Include (Bullet*, LinearMath, DirectX, GL, curl, fbxsdk, jpg, png, steam, zlib, cJSON) is
third-party and should not be edited.


API design patterns (preserve these)
------------------------------------

The public interfaces are what existing games (The Universal, Elemental) compile against. Keep them stable.

1. **C-linkage free functions with a module prefix.** `InterfaceXxx`, `EngineXxx`, `ModelXxx`, `SysXxx`,
   `PlatformXxx`, `HTTPXxx`, `EntityManagerXxx`. Declared `extern` in the public header inside
   `#ifdef __cplusplus extern "C" { #endif`. Default arguments are used in a few places (C++-only callers).
2. **Integer handles, not pointers.** Textures (`TEXTURE_HANDLE` = int), models, vertex/index buffers, overlays,
   images, fonts, archives, UI textboxes/dropdowns are all `int` handles. `NOTFOUND` (-1) means invalid/failed.
   Release with the matching `...Release...`/`...Free...` call (`SAFE_RELEASE_TEXTURE(h)` for Interface textures).
3. **Callbacks are C function pointers** typedef'd as `fnXxx` / `XxxHandler` / `XxxCallback`, usually with a
   `void* pUserParam` or `uint32 ulParam`.
4. **Init / Update / Render / Free lifecycle.** Each module has `XxxInit*`, `XxxUpdate( float fDelta )` (or `uint32` ms),
   optional `XxxRender`, and `XxxFree` / `XxxShutdown`.
5. **Instance classes behind the C API (newer refactor, in progress).** `InterfaceInstance`, `EngineInstance`,
   `UIInstance` hold state that used to be file-globals. The C functions forward to the main singleton
   (`InterfaceInstanceMain()`, `EngineInstanceMain()`). New functionality should go into the instance class
   *and* get a C wrapper if it belongs in the public API. Many members are still public with
   `// TODO - Make these private` notes.
6. **Modules inside a library** derive from small base classes (`InterfaceModule`, `EngineModule`) which receive the
   instance + device pointer and get `ReleasePreGraphicsDeviceReset()` / `RestorePostGraphicsDeviceReset()` hooks.
   Anything owning D3D resources in DEFAULT pool must handle device reset this way.
7. **Factory registration macros** for extensible types: `REGISTER_ENTITY( Class, "Name" )` (EntitySystem),
   `REGISTER_REQUEST_HANDLER( Class, "path" )` (WebServer). Each derived .cpp uses the macro at file scope.
8. **Renderer back-ends are selected by preprocessor + per-backend subfolders**: `DirectX\`, `OpenGL\`,
   `Marmalade\`, `Win32\`, with file suffixes `...DX.cpp`, `...GL.cpp`. Only DirectX 9 is real (see below).


Typical application lifecycle
-----------------------------

Hand-rolled (Samples\00..02):

    WinMain
      InterfaceInitWindow( title, &WNDCLASSEX, bAllowResize );  ghwndMain = InterfaceGetWindow();
      InterfaceInitDisplayDevice( 0 );      // creates D3D9 device
      InterfaceInit( TRUE );                // loads default fonts / core textures
      EngineInitFromInterface();            // only if using Engine
      loop (PeekMessage / else MainUpdate):
          EngineUpdate( TRUE ); ModelRenderingUpdate( ms );   // 3D apps
          InterfaceNewFrame( clearCol );
          InterfaceBeginRender();   ...3D render... draw 2D...   InterfaceDraw();   InterfaceEndRender();
          InterfacePresent();
      InterfaceFree();                      // (+ EngineFree( TRUE ) when the Engine was used)

Via GameCommon\Platform (PlatformWin32.cpp owns `WinMain`): the app must provide
`MainInitialise()`, `MainUpdate()`, `MainHighFreqUpdate()`, `MainShutdown()`, `MainOnPress(x,y)`,
`MainOnRelease(x,y)`, `MainOnReleaseRightButton(x,y)`, and calls `PlatformInit( name, bAllowResize, bAllowSleep )`.

2D drawing is layer-based and batched: `InterfaceRect/Text/...( nLayer, ... )` queue primitives, and
`InterfaceDraw()` flushes them. Textured drawing requires creating an overlay per texture per frame
(`InterfaceCreateNewTexturedOverlay( layer, hTex )`) then drawing into it (`InterfaceTexturedRect( overlay, ... )`).
Colours are packed `uint32` 0xAARRGGBB.

The working directory at runtime must be `Exe\` (data files are loaded relative to it, e.g. `Data\Samples\...`).


Pub\LibCode layout
------------------

    Pub\LibCode\CodeUtil   Sys<Platform>.c/.cpp (Windows, Unix, GTK, Marmalade, consoles), Archive, AsyncFile,
                           StringFunctions, SysProfiling
    Pub\LibCode\Interface  Common\ (InterfaceInstance, Canvas, Overlays, Fonts, texture lists, options)
                           DirectX\ (DX9Device, DX11Device stub, FontDX, Image, Jpeg), OpenGL\, Marmalade\, Win32\
    Pub\LibCode\Engine     Engine.cpp, EngineCamera, EngineInstance, EngineMesh, ModelFiles/ModelArchive (ATM
                           load/save), ModelRendering, ModelMaterialData, SkinnedModel, Loader, Maths
                           DirectX\ (EngineDX, TextureManagerDX, ShaderEffectsDX, ShadowMapDX, CascadeShadowMapDX,
                           PostProcessDX, SkinMesh*, OculusDX ...), OpenGL\, FileFormats\ (3ds/obj/fbx),
                           Scene\ (SceneMap), RenderScene\, BSPRender\, CollisionMaths\ (3rd-party-ish maths)
                           Skeleton\ (experimental skeletal animation: BVH clips, retargeting, CPU skinning,
                           .atm chunks 0x1C-0x1E - see Pub\skeletalanimation.md)
    Pub\Projects           *.vcxproj for each lib; Pub\Libraries.sln builds them all
    Pub\Libs               Output .libs + prebuilt third-party .libs (curl, ssl, fbxsdk, bullet...)
    Pub\Objs               Intermediate files

Internal (non-public) headers live next to their .cpp in LibCode and are included with relative quotes.
EngineEx.h / InterfaceEx.h reach into LibCode on purpose to expose the instance classes.


GameCommon
----------

Source-level component library: an app adds the .cpp files of the modules it wants to its own project
(e.g. ModelConverter compiles `..\GameCommon\RenderUtil\RenderObject.cpp`). There is no GameCommon .lib/.vcxproj.
See GameCommon\Readme.md for the module list. Additional notes:

- **UIX** (not in the readme) is the newer retained-mode UI (`UIXPage`, `UIXButton`, `UIXListBox`, ...,
  reserved button IDs from 0x550000). **UI** is the older immediate-mode UI (`UIInstance::ButtonDraw` each frame).
  Prefer UIX for new screens; keep UI working for existing ones. **Before changing UIX, read
  GameCommon\UIX\UIX.md**: changes are additive and opt-in, and the harness in Tests\UIXTests must still pass.
- **Platform** is C-linkage like the Pub APIs; Win32, Marmalade and Steam-commerce implementations.
- **Physics** wraps Bullet (`btBulletWorldImporter` etc are vendored Bullet extras). BulletFileLoader is vendored.
- **WebServer\Tcp4u** and **tcp4u** are vendored copies of the tcp4u library.
- **Util\cJSON.c**, **Util\Blowfish** are vendored. (`Pub\LibCode\Interface\Common\cJSON.c` is another copy.)
- **Voice** is first-party (from Mitgames' MitVoice) but needs the vendored Opus and SpeexDsp libs; its tests live in
  The Universal's UniTests (Voice\Voice.md).


Samples & Tools
---------------

- Samples\Samples.sln: 00_HelloWorld (Interface only), 01_BasicInterface, 02_BasicEngine (ATM model + camera),
  04_MilkdropPlayer (links Milkdrop source). 03_ArcadeGameSample.vcxproj exists but is not in the .sln, its file
  paths are broken (`..\..\Samples\...`), and the game itself is a placeholder.
- Tools\Tools.sln: **ModelConverter** (main ATM authoring tool: FBX import/export, materials, sub-models, UV unwrap,
  primitives) and **SceneEditor**. Both link the `Tool Debug/Tool Release` Engine build (`EngineTool[D].lib`, `TOOL` define).
- Tools\MaxATMExporter: a Python script for 3ds Max 2022+ that exports .atm models directly (see its README.md),
  with a test (`test_atm_writer.py`) that runs without Max. Not part of any solution.
- Tools\TileLandscapeGen, TreeSpriteGen, InteriorMapEditor: source only, **no project files**. They contain
  their own *forked, diverged* copies of GameCommon modules (Platform, UI, Landscape...). Do not assume they match
  GameCommon and do not "sync" them without being asked.


Build system
------------

- Visual Studio 2022, toolset **v143**, MSBuild `.vcxproj` / `.sln`. No CMake for first-party code
  (the CMakeLists.txt files are vendored Bullet ones). Git repo, published on GitHub; working copies use
  `core.autocrlf=true`, so files are CRLF on disk.
- Character set **MultiByte** (not Unicode) — Win32 calls use the `A` variants via `char*`. Keep it so.
- Static CRT: `/MT` (Release) and `/MTd` (Debug). Every lib and app must agree.
- Warning level 3. No explicit C++ language standard set (compiler default, C++14 on v143).
- **Win32 (x86) is the primary platform.** x64 configurations exist for CodeUtil/Engine/Interface/MilkdropPlayer
  but are not what the samples/tools use.
- Build order: CodeUtil -> Interface -> Engine (Pub\Libraries.sln) -> apps. Apps link libs from `Pub\Libs` and
  `Pub\Libs\DirectX`.

Solution configurations and the key defines they set:

| Configuration | Key defines | Output |
|---------------|-------------|--------|
| Debug / Debug DX9  | `WIN32 _DEBUG ENGINEDX TUD9` | `EngineD-DX9.lib`, `InterfaceD-DX9.lib`, `CodeUtilD.lib` |
| Release / Release DX9 | `WIN32 NDEBUG ENGINEDX TUD9` | `Engine-DX9.lib`, `Interface-DX9.lib`, `CodeUtil.lib` |
| Tool Debug / Tool Release | as above + `TOOL` (+ `STANDALONE` in tools) | `EngineToolD.lib` / `EngineTool.lib` |
| Debug DX11 | `TUD11` | experimental, incomplete |
| Debug GL / Release GL | `USING_OPENGL` | experimental, incomplete (`...-OGL.lib`) |

All configs also define `_CRT_SECURE_NO_WARNINGS` and `_CRT_NONSTDC_NO_DEPRECATE`. Library naming:
`<Name>[D][-DX9|-DX11|-OGL].lib` (`D` = debug).

Other preprocessor switches seen in code: `UNIX`, `USE_GTK_INTERFACE`, `IW_SDK` (Marmalade), `SERVER`, `MEMLEAK_DEBUG`,
`USE_D3DEX_INTERFACE` (always forced on in Engine.h), `DIRECT3D_VERSION` (used to gate DX-specific declarations
in public headers), `WINUSERAPI` (gates HWND-using declarations), `OLD_FUNCTION_COMPAT`.


Live vs dead code paths
-----------------------

| Path | Status |
|------|--------|
| DirectX 9 (D3D9Ex) on Win32 | **Live** — the only fully working renderer |
| DirectX 12 (Win32) | Internal prototype — `DX12Device` creates a device, queue, flip-model swapchain, color/depth targets, static and two-frame upload buffers, RGBA8 textures and shader pipelines; supports clear/present/resize, vertex/index draws, seven sampled texture slots, aligned uniform-buffer ranges within a backing buffer, independent front/back stencil state and dynamic reference, surface-compatible and R32F offscreen color targets, sampleable R24G8 depth/stencil targets, and matching no-pixel-shader pipelines; color blend modes use RGB color factors with alpha-specific factors; the sample demonstrates the two-pass 3×3 PCF shadow map and all legacy material blend types; Windows CMake build and visual sample smoke are verified; an opt-in BasicEngine path loads and draws Engine ATM models, attached wheels, root/wheel shadow passes, and captured Interface 2D commands; focused static and fixed-pose skinned image comparisons have been measured; the active Engine camera matrices and position are handed to the renderer each frame, while pixel-level parity, full game scene-state handoff, and production coverage remain outstanding |
| Renderer seam | Internal `IRendererBackend` has lifecycle, tagged Win32-HWND initialization, generation-checked static and per-frame dynamic vertex/index/uniform buffers, RGBA8 textures with full-image updates and opt-in CPU-generated box-filtered mip chains, explicit target-local viewport and surface/target-clamped scissor rectangles, regional color/depth target clears, surface-compatible and R32F offscreen color targets with format-matched pipelines and capability reporting, shader pipelines, seven sampled-texture slots, per-slot point/linear filtering and wrap/clamp addressing (Vulkan checks R32F linear filtering directly; DX12 uses the shader-sample format flag), uniform-buffer ranges up to 64 KiB with backend-aligned offsets and multiple ranges in one backing buffer, 128-byte push constants, optional depth test/write, indexed/non-indexed draws, paired color/depth and depth-only targets, matching depth-only pipelines, and capability reporting for sampleable depth; capabilities include the selected adapter name; both DX12 and Vulkan implement target switching, depth sampling after switching away, and feedback rejection; `Renderer2DBatch` adds ordered, texture/sampler-grouped colored/textured quads, gradient triangles, one-pixel gradient lines, and baseline-positioned glyph runs using a caller-supplied 256-byte glyph table and atlas, with clipping and opaque/alpha/additive blending; the sample demonstrates this 2D batch plus a two-pass 3×3 PCF shadow map and scalar R32F map, falling back to the depth attachment if R32F targets are unavailable; Vulkan snapshots resources into one descriptor set per draw and recycles sets after each frame fence; Windows CMake builds both backends and all DXIL/SPIR-V sample shaders; Vulkan and DX12 have Windows visual sample smoke runs, including all legacy blend modes on an NVIDIA GeForce RTX 3060; DX12/Vulkan focused captures are pixel-identical on the tested NVIDIA adapter; Engine texture/material copies request full CPU box-filtered mip chains and the basic material provider honors low-LOD point-filtering flags; opt-in one-shot GPU readback now captures nonblank BasicEngine frames on DX12, Vulkan, and DX9; corrected native-BGR captures show DX12/DX9 mean differences of 0.2302 (caveman), 0.131 (A tractor at camera scale 4), and 0.1639 (fixed-pose skinned caveman), while DX12/Vulkan are identical on those assets; Intel UHD 750 coverage and broad scene parity remain unverified; the opt-in Engine model path is exercised from BasicEngine on DX12 and Vulkan; the static/keyframe ATM submission seam in ModelRenderingDX forwards through an optional callback and preserves RenderDXMesh fallback when unset, with copied A tractor root shadow/main smoke passing on both APIs; skinned `.x` submission, other applications, and production migration remain outstanding |
| OpenGL (`USING_OPENGL`) | Partial; compiles in places, not maintained |
| DirectX 11 (`TUD11`) | Experimental; many `#ifdef TUD11` branches in DX code but not a working build |
| Vulkan (Win32 surface) | Internal prototype — the optional backend target creates a Win32 Vulkan surface, instance/device/swapchain, per-image depth targets, static and two-frame host-visible buffers, RGBA8 textures and shader pipelines; supports clear/present/resize, vertex/index draws, seven sampled texture slots, aligned uniform-buffer ranges snapshotted per draw in descriptor sets, independent front/back stencil state and dynamic reference when the selected depth format has stencil, surface-compatible and R32F offscreen color targets when supported, sampleable depth/stencil targets, and matching no-fragment-shader pipelines; the sample demonstrates a two-pass 3×3 PCF shadow map and all legacy material blend types; connected to Engine models, wheels, root/wheel shadow passes, and captured Interface 2D commands in an opt-in BasicEngine runtime; does not replace legacy Engine rendering; Windows CMake and DXC SPIR-V shader builds and GeForce RTX 3060 visual smoke are verified; cross-backend parity and Intel UHD 750 coverage remain unverified |
| Marmalade (mobile SDK) | Dead (SDK discontinued); keep files, don't extend |
| Unix / GTK CodeUtil | Historic server/tool builds; not built from these solutions (`CodeUtilLinux.vcxproj` exists) |
| Oculus VR (`OculusDX`, `EngineEnableVR`) | Legacy, old LibOVR |
| Skeletal animation (`ModelSkeleton*`, `Skeleton\`) | New, experimental (2026). Production path is DX9 CPU skinning; opt-in DX12/Vulkan integration also CPU skins, with measured visual parity still incomplete |
| D3DX .x skinned meshes (`SkinnedModel`, `SkinMesh*DX`) | Older, separate; compiled out under `TUD9` |

When changing a public function, update the live DX9 implementation; update other back-ends only if they
contain that function and the change is mechanical (signature), so they don't silently rot further.

The root CMake project builds the experimental `AntiquatedRendererBackend` library and the `RendererBackendSample` executable with Win32 windowing. `ANTIQUE_ENABLE_VULKAN` and `ANTIQUE_ENABLE_DX12` select backend sources; DXC compiles the sample shader formats for the enabled backends. This is not yet a CMake build of the Engine or Interface modules. The staged renderer integration work is recorded in [`docs/rendering/WIN32_RENDERER_PLAN.md`](docs/rendering/WIN32_RENDERER_PLAN.md).

`Pub/LibCode/Engine/Renderer/EngineRendererMesh` is an internal snapshot bridge for `EngineMesh` vertices and
material-indexed subsets. `EngineRendererModel` adds opt-in static/keyframe model submission through a caller-owned
material provider. Both build with the Engine Debug DX9 project for Win32 and x64. The opt-in basic provider supports
Vulkan/DX12 material pipelines, textures, and depth-map receiver shading, and the standalone sample exercises a
fixture caster/receiver scene. Its `blend-sort-smoke` fixture draws one opaque subset and two overlapping transparent subsets at different view depths. For static models, the basic provider sorts blended material subsets behind opaque subsets and back-to-front by their view-space bounds centers; animated models and custom providers retain source order. This does not sort triangles within a material or transparent models across the scene. The opt-in BasicEngine integration routes `ModelLoad` through `EngineRendererLoadedModel` on DX12 and Vulkan, draws four A tractor wheel instances, and completes root/wheel shadow passes on both. `EngineRendererLoadedModel` registers attached LOD, wheel, and turret render children with the texture bridge and scene adapter. `EngineRendererLegacyModelQueue` provides a reusable opt-in `ModelRender` queue that supports a documented subset of render flags and can capture recursively submitted attachments with an any-count pass; `SHADOW_PASS` is accepted and tested on both APIs, and `LIGHTING_OVERRIDE` preserves the caller's light-enable state for models marked no-lighting. A fixed-pose caveman fixture confirms that enabling the override changes rendered lighting (1.7213 mean RGB between the two DX12 images) while DX12/Vulkan remain pixel-identical in each setting. The legacy Engine applies its game-provided projected-shadow transform before submitting attached children, so the queue receives the final world matrix; visual parity for that game-specific callback remains open. `EngineRendererEngineSceneState` captures the active Engine camera and primary directional light for renderer draw contexts; applications still own frame lifecycle, root and attachment transforms, unsupported flags, and broad visual parity. The queue does not replace `ModelRenderingDX`. BasicEngine also captures and submits Interface 2D commands, while application callbacks that issue direct DX9 drawing remain device-bound. See the renderer plan for the Win32 integration sequence.

`Engine/Renderer/EngineModelBasic.hlsl` defines a first static-mesh shader variant and compiles for DXIL and SPIR-V
through the renderer CMake target. `EngineRendererBuildBasicMaterialConstants` packs explicit caller-supplied
transforms, lighting, diffuse/specular colors, and specular power without reading D3D9 state. `EngineRendererBasicMaterialProvider`
adds diffuse/normal/specular/relief texture bindings at legacy slots 0/2/3/6, a sampleable depth shadow map at slot 5,
tangent-space normal mapping, specular highlights, opt-in 12-step parallax, opaque/alpha/additive pipelines, and opaque or
alpha-tested depth shadow casters. Receiver shading applies 3x3 PCF with caller-provided bias, floor, strength and atlas region.
The provider delegates Engine texture conversion to an injected resolver; it skips unsupported shadow materials and rejects
unsupported legacy blend modes. Depth-only pipelines can include a pixel shader with no color output for alpha testing. The
renderer sample creates an `EngineMesh` with a sample-only CPU `BaseMesh`, wraps a ground receiver and alpha-tested caster
in `MODEL_RENDER_DATA` subsets, and runs them through `EngineRendererModel` and the production basic provider on Vulkan and
DX12. It exercises diffuse/normal/specular/relief resolution, material selection, alpha-tested caster submission, shadow-map
sampling, and PCF. The material fixture and texture source are sample-only; the Engine ATM material loader and production
texture manager are not linked. BasicEngine separately verifies opt-in Engine model and shadow submission without replacing
legacy `ModelRenderingDX`.
`EngineRendererTextureCache` caches resolver-supplied RGBA8 copies by Engine texture handle; new textures must be resolved
outside an open frame, and live handle invalidation remains caller responsibility. A transitional
`EngineRendererDX9TextureSource` extracts loaded D3D9 textures into RGBA8, but requires a live D3D9 device and does not solve
local/archive path resolution for production assets.

The sample loads `Tools/TreeSpriteGen/Exe/Data/TreeModel1.atm` by default through `RendererSampleLoadStaticATMModel`; pass
`atm-v1` after the backend name to load `Exe/Data/ball1.atm`, or run `RendererBackendSample inspect-atm <path>` to report
sample-reader coverage, blend types, and WIC-decode embedded material maps without opening a window. The sample-only reader inflates ATM v1 and v2 and supports standard or
compressed positions, normals when present, standard or compressed UVs, 16-bit face indices, colours, per-face material
attributes, multiple materials, and embedded diffuse/normal/specular channels. It reads only the first vertex-keyframe
pose and submits it as static geometry; it explicitly rejects skeleton and skin chunks. A repository audit inspected all
10 ATM files under `Exe` and `Tools`: 9 static files parsed, including the three-material tractor, while the skinned
caveman was rejected. The caveman diffuse payload decoded through WIC; a generated multi-channel fixture decoded the same
embedded BMP payload through diffuse, normal, and specular channels. `ball1.atm` has no material chunk, so the reader supplies one default material. Both default assets
submit through the production Engine renderer wrapper/provider on Vulkan and DX12. A separate fixture continues to cover
relief and multiple material maps. `Tools/RendererParity/TestEngineMaterialSubsetSort.ps1` runs the synthetic opaque-plus-two-transparent material fixture on DX12 and Vulkan. A scan of the copied A tractor install's 436 local ATM files found 420 supported by the sample reader, including 72 with transparent materials but none mixing opaque and transparent materials across multiple subsets. This is not a replacement for the production ATM loader; nested models, animated
keyframes, skinning, external/archive texture resolution, and legacy scene ordering remain unsupported by the sample.

`EngineRendererATMTextureSource` maps the material texture handles of registered loaded models to an injected image
decoder, using retained encoded channel bytes when available or delegating file-backed names to the application's
path/archive loader. The ATM loader preserves external texture filenames for this provider without invoking the legacy
DX9 texture loader. BasicEngine resolves filesystem paths and optionally a mounted TUA archive through
`BASICENGINE_RENDERER_ARCHIVE`; the copied A tractor archive fixture enumerates a TUA image, forces archive-only reads,
and verifies WIC decode, renderer upload, material binding, and draw submission on DX12 and Vulkan. This exercises the
archive path with an assigned diffuse channel because the tractor ATM has no external maps. Models must be unregistered
before their render data is released. ATM
diffuse/normal/specular and relief bytes are retained only when `ModelFiles.cpp` is compiled with
`ENGINE_RENDERER_RETAIN_CPU_ASSETS` (the legacy DX9 configurations leave it off). This keeps the decoder and archive
policy outside the renderer. `EngineRendererWICImageDecoder`, built by the Engine Visual Studio target, converts Windows
Imaging Component image frames to tightly packed RGBA8 and accepts an application file/archive callback; the standalone
sample and BasicEngine use it. `EngineRendererATMAssetBridge` coordinates model registration, texture prewarming,
invalidation, and shutdown while the backend frame is closed. `EngineRendererSceneAdapter` registers model snapshots and
preserves caller model order; the basic provider sorts blended subsets within static models. Windows CMake links the system
WIC and COM libraries without an extra image runtime dependency. DX12 and Vulkan sample runs on the NVIDIA RTX 3060
exercise embedded ATM image decode and static ATM geometry load. BasicEngine loads `atTractor.atm` through `ModelLoad`
(handle 0, 499 vertices, 936 indices, 3 materials, 2 submodels), registers four wheels, mounts the copied install's TUA
archive, and completes draw/present plus shadow passes on DX12 and Vulkan. The integration fixture separately exercises
archive image read/decode/upload and material binding with a TUA image assigned to a vehicle material. A full app can enable
`ENGINE_RENDERER_USE_ENGINE_FILE_IO` so model paths use `SysFileAllocateAndLoad`; that function currently reads local paths
through `SysFileOpen`/`fopen` and does not resolve archive entries. Archive assets use the separate explicit-handle
`Archive` API, so each application still needs to supply its archive resolver.


Known quirks / gotchas
----------------------

- `StandardDef.h` fakes windows.h types. Including `<windows.h>` *after* it causes redefinition errors —
  always include `StdWinInclude.h` first in files that need Win32.
- `StandardDef.h` defines `max`/`min` macros (unless `NOMINMAX`), which break `std::min/max` and `<algorithm>`.
- `VECT`, `D3DMATRIX`, `uint32`, `BOOL` are defined in several headers behind guard macros
  (`MIT_TYPES`, `BASETYPES`, `UINT32_DEFINED`, `D3DMATRIX_DEFINED`, `TRACTOR_ENGINE_H`). Keep those guards
  intact when touching type definitions; include order matters.
- `StandardDef.h` contains game-specific globals (`gnHeightmapWidth`, `AN_ITEM`, `MAX_PLAYERS_ON_CLIENT`) from
  The Universal — existing games rely on them; don't remove.
- Header guards are named after the old project: `TRACTOR_*_H`, `UNIVERSAL_*_H`.
- `uint32` is `unsigned __int32` on Win32 but Interface.h's fallback typedef is `unsigned long` — same size on
  Win32, differs on x64 Unix. Don't add more fallbacks.
- Typos baked into identifiers (`eCompronentBehaviourTypes`, `DXHeirarchyContainer`, `EngineCameraSetOthorgonalView`)
  are part of the API. Don't rename public ones; new code can use correct spelling.
- Windowed device init re-applies the Interface's standard window style (captioned, or popup), except to a `WS_CHILD`
  window: tools that host the view in their own dialog (ModelConverter) keep the style they created it with.
- Paths in source use backslashes in string literals (`"Data\\Samples\\caveman1.atm"`).
- The only automated tests are the UIX harness (Tests\UIXTests, see GameCommon\UIX\UIX.md). Elsewhere, verification
  = build the affected solution(s) and run a sample/tool.
