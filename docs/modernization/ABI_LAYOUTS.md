# Public header ABI layout baseline

The compatibility project compiles public headers as a consumer for Win32 and x64. These checks pin layout evidence; they do not declare the full engine supported on x64. Binary interoperability across Win32 and x64 is not promised. Each architecture has its own public ABI baseline, and changes require review against consumers for that architecture.

| Type/member | Win32 | x64 | Notes |
|---|---:|---:|---|
| `void*` | 4 | 8 | Native pointer width. |
| `BOOL` | 4 | 4 | Fixed-width public boolean. |
| `VECT` | 12 | 12 | Three 32-bit components. |
| `ENGINE_OPTIONS` | 4 | 4 | `bDoCacheImagesToDDS` offset 0 on both. |
| `ENGINE_COLOUR` | 16 | 16 | Same layout. |
| `ENGINE_LIGHT` | 104 | 104 | `Position` offset 52, `Direction` 64, `Range` 76 on both. |
| `ENGINEBUFFERVERTEX` | 48 | 48 | `color` offset 24 and `tangent` 36 on both. |
| `ENGINEMATERIAL` | 68 | 68 | Same layout. |
| `FONT_UVCHAR` | 28 | 28 | Same layout. |
| `INTERFACE_TRUETYPE_PARAMS` | 28 | 40 | Pointer-bearing; `szFallbackImage` offset 20 on Win32 and 24 on x64. |
| `SYS_LOCALTIME` | 14 | 14 | Same layout. |
| `SYS_PROFILE_STAT` | 288 | 288 | Same layout. |

`Tests/Compatibility/AbiLayoutTests.cpp` contains architecture-specific compile-time assertions and prints the measured summary. `BuildAndTestWindows.ps1` builds and runs both fixtures. The x64 report is header-only evidence: the library, tools, renderer, sample, packaging and runtime test matrix remains incomplete for x64.
