# Build-system parity matrix

This is a target-by-target status ledger. A build system is first-class only when it has a documented configure/build/test command and a clean-checkout gate for that target. A source-list match alone is not parity evidence.

| Target | Visual Studio project / evidence | CMake target / evidence | Current status |
|---|---|---|---|
| Legacy Windows libraries, tools and DX9 samples | `.sln`/`.vcxproj`; `BuildAndTestWindows.ps1 -PlatformToolset v145` passed locally; Windows 2022 workflow passed historically at recorded commit (workflow currently disabled) | None for the complete solutions; selected utility targets are represented | Visual Studio supported; CMake solution parity open |
| Windows Win32 CodeUtil library | `Pub/Projects/CodeUtil.vcxproj` | Root `CodeUtilWindows` target mirrors its six source files; CMake/MSVC v145 build and CTest passed locally | Initial target parity in place; clean-worker CMake gate open |
| Windows x64 CodeUtil library | `Pub/Projects/CodeUtil.vcxproj` | Root `CodeUtilWindows` target; CMake/MSVC v145 build and CTest passed locally, including pointer-width create/join smoke | New API passes; legacy `SysCreateThread` still emits C4311 due to its compatibility-preserved 32-bit return type |
| Linux x64 CodeUtil library | `Pub/Projects/CodeUtilLinux.vcxproj` declares the five-source x64 target; no clean Linux project build recorded yet | Root `CodeUtilLinux` target mirrors those five sources; GCC 13.3 build and CTest smoke passed in Ubuntu 24.04 WSL | CMake target implemented; clean-worker CI and actual Visual Studio Linux project build remain open |
| Portable GameCommon utilities | `Pub/Projects/GameCommonUtilities.vcxproj` mirrors `SortedList.cpp` and `StringFunctions.cpp`; Windows library-solution build and Win32 smoke test passed | Root `GameCommonUtilities` target uses the same source list; CMake/MSVC Win32/x64 and CMake/GCC Linux x64 builds and CTest smoke passed | Initial source parity and host tests pass; clean-worker gate and engine/app integration remain open |
| Other engine libraries, applications and target platforms | Varies; see [platform support](PLATFORM_SUPPORT.md) | None | Not yet represented by the root CMake build |

## Linux CodeUtil commands

```sh
cmake -S . -B "$HOME/.cache/antiquated-engine-cmake" -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build "$HOME/.cache/antiquated-engine-cmake"
ctest --test-dir "$HOME/.cache/antiquated-engine-cmake" --output-on-failure
```

The CMake project currently supports CodeUtil on Windows and Linux; other operating systems fail configuration rather than silently producing an empty build. It does not fetch dependencies. Keep the CMake and Visual Studio source lists aligned until they can share a generated or common source manifest.
