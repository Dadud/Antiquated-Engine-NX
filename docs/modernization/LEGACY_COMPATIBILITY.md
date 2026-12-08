# Legacy compatibility contract

## Preserve

- Existing exported function names and calling conventions in `Pub/Include`.
- Numeric enum values, public struct size/alignment/field offsets and handle semantics.
- ATM v2 parsing and old asset semantics; add format support without breaking old reads.
- Existing `GameCommon` inclusion pattern and legacy Win32/DX9 path until the owning games are tested.
- Existing saved data, configuration and network formats once inventoried.

## Change method

Add versioned structs (`size`, `version` fields), opaque handles and new functions. Keep old function as an adapter. Use compile-only consumer fixtures and ABI layout snapshots; compare 32-bit and 64-bit layouts explicitly. Introduce deprecation in docs first, then warnings only after consumers are measured. Never repurpose an enum value or reinterpret a serialized field.

## Required compatibility suite

Build public header fixture in old toolchain and supported new toolchains; test known ATM corpus and legacy converter; run original game projects when available; compare renderer golden images; load existing saved worlds/configs; verify protocol traces with real client/server owners; perform upgrade and rollback. Elemental and The Universal are named consumers in project docs, but their full source/build is not present in this repository, so passing local sample builds is not consumer certification.
