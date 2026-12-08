# Platform support plan

The matrix is a proposed destination, not current support. “Target” means build, package, automated smoke test, and manual validation before claiming support. SDL3 lists many known-to-work targets but explicitly says it does not test all of them: https://wiki.libsdl.org/SDL3/README-platforms. Tool support alone is insufficient.

| Target | Current evidence | Proposed tier and gates |
|---|---|---|
| Windows x64 | Legacy Visual Studio projects; some x64 configurations; current tested baseline is Win32 | First modern desktop target; MSVC x64 CI; DX9 compatibility only where existing x86 consumer needs it; modern backend prototype. |
| Windows ARM64 | No validated app build | Later desktop tier; ARM64 dependency inventory, native build and device smoke test; x64 emulation is not native support. |
| Linux x64 | Historical CodeUtil Linux source/project; no first-party root build | First non-Windows target after CMake/core split; SDL host, Vulkan/OpenGL backend, distro CI/container and real-driver test. |
| Linux ARM64 | No validated target | Follow Linux x64; build on native ARM64 or validate cross build plus device. |
| Steam Deck / SteamOS | SteamOS is Linux-based; Deck can use native Linux or Proton | Prefer native x86_64 Linux tier; Proton is a compatibility route for Windows builds, not proof of native port. Validate controls, text scale, suspend/resume, display modes and performance on hardware. Valve docs: https://partner.steamgames.com/doc/steamhardware/compat. |
| Legion Go / similar handhelds | Hardware may run Windows or Linux distributions; not official SteamOS support | Test by actual OS tier (Windows or generic Linux), controls/resolution/power. Do not label Legion Go as SteamOS. |
| macOS Apple Silicon | No app shell/build | Native arm64 tier after portable core and Metal-capable renderer; CI on Apple silicon and notarization/signing requirements. |
| macOS Intel | No app shell/build | Optional universal binary with arm64+x86_64 if product demand; Apple describes universal packaging and testing both slices: https://developer.apple.com/documentation/apple-silicon/building-a-universal-macos-binary. |
| iOS | No app lifecycle/input/audio integration | Separate mobile tier; touch/lifecycle/storage, Metal, signing and device tests required. Requires macOS/Xcode. |
| Android arm64-v8a | No NDK build or application layer | First mobile ABI target; NDK CMake, lifecycle/input/audio/storage, Vulkan/GLES device matrix. NDK ABIs: https://developer.android.com/ndk/guides/abis. |
| Android x86_64 | No validated ABI | Emulator/optional devices; build/test as separate ABI. Do not assume all native libraries support it. |
| WebAssembly WebGPU | No browser target | Later target; Emscripten + async main loop/filesystem/network adaptation, browser WebGPU feature detection, supported-browser smoke matrix. Emscripten uses Emdawnwebgpu over browser WebGPU: https://emscripten.org/docs/porting/multimedia_and_graphics/WebGPU-support.html. |
| WebAssembly WebGL2 | No browser target | Fallback tier if modern renderer supports GLES/WebGL; verify shader/format limits, storage quota and browser input/audio policies. |
| Headless server | No dedicated server target found | Portable core without renderer/window; explicit server target, deterministic update tests, bounded resources and Linux x64 CI first, ARM64 optional. |

## Shared release gates

For every claimed row: clean configure/build; unit and format tests; platform-specific smoke app; known GPU/driver/browser versions; packaged runtime dependency audit; input/audio/network test; crash/log capture; measured memory/startup/frame budget; and upgrade/rollback plan. Track capabilities separately from targets. Mobile and Web should not inherit desktop assumptions about threads, filesystem, synchronous I/O, or process lifetime.
