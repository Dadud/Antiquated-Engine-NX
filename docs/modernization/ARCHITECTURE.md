# Target architecture

## Constraints

Keep legacy clients compiling against stable C functions, handles, struct layouts, and ATM readers. Migrate by adapters around existing modules. Avoid a flag-day rewrite and keep the existing Win32 DX9 shipping path available until a replacement passes visual and compatibility acceptance.

## Proposed layers

1. **Stable facade:** current `Pub/Include` ABI, deprecated only by additive annotations/documentation. New APIs use explicit size/version fields or opaque handles.
2. **Portable core:** math, serialization, asset identifiers, deterministic update contracts and logging; no HWND, D3D, OS path or process-global device assumptions.
3. **Platform services:** window/input/audio/filesystem/thread/clock/network interfaces. SDL3 is a candidate host layer, not a renderer or engine rewrite.
4. **Resource/asset services:** typed handles, explicit ownership, async completion, cancellation, bounded decode, cache policy and diagnostics.
5. **Renderer interface:** resource and command boundary with capability queries. DX9 adapter remains; one modern backend prototype measures API translation cost.
6. **GameCommon systems:** UI, physics, audio, networking and gameplay helpers depend on services, not concrete Windows globals.
7. **Tools and editor:** re-use core loaders and schemas; editor automation runs through explicit validated commands.

## Migration shape

First establish characterization fixtures for ABI layouts, ATM files, rendering, and update behavior. Build the existing code in CI. Create seams around a single concern at a time (TLS/fetch, file service, renderer device, then input/audio). Keep adapters at module boundaries and compile old consumers. Maintain CMake and Visual Studio project files as equal first-class build descriptions, with an explicit target parity matrix and CI gates for both. Do not force vendored files into a new style.

## Known coupling to unwind

Global device/window state; Win32 types in public and internal headers; callback-based serial scene loading; raw-pointer UI ownership; direct D3DX shader/resource calls; fixed arrays; mixed compile-time backends; consumers embedding GameCommon files into their own projects; runtime cwd dependence on `Exe`.

## Parallel work opportunities

Once the CI/contract fixtures exist, dependency/license inventory, security hardening, asset format/converter design, and platform host prototype can be researched independently. Avoid parallel edits to shared public headers, project files, or renderer ownership until interfaces are agreed.
