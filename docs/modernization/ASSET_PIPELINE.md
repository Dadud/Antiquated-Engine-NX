# Asset pipeline

## Current format path

ATM v2 is a custom chunked model container; zlib compresses data after the header, unknown chunk IDs are skipped, and nested ATMs represent submodels. `ATMFormat.md` is the working format reference. Engine loaders and `Tools/ModelConverter` are compatibility-critical. Scene/world loading delegates external asset fetch through app callbacks and is serialized.

## Proposed stages

1. Inventory real assets from authorized game installs, hash them, record format/version/features and licensing; no asset data is currently available for exhaustive corpus testing.
2. Add ATM parser validation: checked arithmetic, file-size limits, chunk boundaries, decompression cap, malformed corpus and fuzz target. Preserve valid v2 inputs.
3. Improve converter round-trip tests and machine-readable reports. Keep old ATM output stable by golden hash/semantic tests.
4. Prototype glTF 2.0 import/export as interchange, not immediate replacement. Track extension use and unsupported features: https://registry.khronos.org/glTF/.
5. Evaluate KTX2/Basis Universal for portable texture delivery, and meshoptimizer for mesh/index/vertex compression. Measure load/decode and visual quality on target GPUs. References: https://github.com/KhronosGroup/KTX-Software and https://github.com/zeux/meshoptimizer.
6. Add a versioned bundle/manifest and content-addressed cache only after update/download requirements, signatures and retention policy are known. Zstandard can be benchmarked alongside zlib: https://github.com/facebook/zstd/blob/dev/doc/zstd_compression_format.md.

## Security and compatibility rules

Never trust counts, sizes, paths or decompressed size in an asset. Use checked arithmetic, strict limits, canonical paths and clear errors. No silent ATM rewrite; old game reads remain. New bundle must declare schema/version and required features. Tools should report lossy conversion and unsupported content rather than silently discard it.

## Acceptance

Every corpus fixture loads in old and new readers; converter roundtrip preserves geometry/material/animation within documented tolerance; malformed files fail boundedly without crash or unbounded allocation; deterministic metadata and reproducible output are checked in CI; target load-time/memory budgets are measured on representative hardware.
