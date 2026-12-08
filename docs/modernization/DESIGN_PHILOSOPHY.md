# Design philosophy

1. **Keep what users rely on.** Public ABI, ATM v2, and DX9 behavior are compatibility contracts until proven otherwise.
2. **Migrate in slices.** Add seams and adapters; keep a working baseline at each step.
3. **Make ownership explicit.** Resource lifetimes, threads, cancellation, error propagation and persistence must be visible in APIs.
4. **Prefer bounded failure.** Validate sizes, paths and input; fail clearly instead of corrupting state or allocating without limit.
5. **Portability is tested evidence.** A source stub or upstream library platform table does not make the engine supported.
6. **Optional capabilities stay optional.** Renderer backends, online services, AI providers and editor automation should be selected explicitly.
7. **Builds are reproducible.** Pin tools/dependencies and test from a clean checkout; avoid local-machine assumptions.
8. **Tools serve creators.** Keep command actions inspectable, reversible and documented; generated assets remain reviewable artifacts.
9. **License and trust are architecture.** Network verification, dependency provenance, and user consent are core design inputs.
10. **Measure before replacing.** Compare correctness, performance, maintenance and integration cost on representative workloads.

These are project proposals that guide modernization; they do not authorize breaking changes or automatic dependency selection.
