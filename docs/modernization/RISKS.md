# Risks and unknowns

| Risk | Likelihood / impact | Mitigation / decision gate |
|---|---|---|
| Shipped games break on ABI/API or asset changes | High / critical | Additive facade, ABI and ATM fixtures, owner sign-off before removals. |
| TLS-disabled HTTP allows asset/update interception | Confirmed / critical | P0 certificate verification and failure tests. |
| Missing game/server source hides runtime contracts | Confirmed / high | Request owner requirements/traces before networking/protocol/platform claims. |
| Partial source paths mistaken for supported features | High / high | Mark partial/unverified; runtime tests and issue closure evidence. |
| Third-party license or SDK redistributability unknown | High / high | SBOM and counsel/owner review before shipping binaries. |
| Cross-platform renderer mapping is larger than planned | High / high | Golden scene prototype, no flag-day migration, maintain DX9. |
| Async/concurrency refactor adds races or deadlocks | Medium / high | explicit ownership, stress/sanitizer tests, single-thread baseline adapters. |
| Asset modernization loses undocumented ATM semantics | Medium / high | real corpus, semantic fixtures, roundtrip and unsupported-feature errors. |
| Browser/mobile sandbox conflicts with sync file/network/process assumptions | High / high | isolate async/virtual FS behavior and prove one narrow target early. |
| AI tools leak project data or apply harmful edits | Medium / high | opt-in provider, scopes, approvals, sandbox, redaction, audit trail. |
| Build depends on machine-local SDK/junction | Confirmed / medium | parameterized bootstrap, dependency policy, clean CI workers. |
| Scope exceeds maintainer capacity | High / high | prioritize P0/P1, name product targets and owners, defer optional tier. |

## Decisions blocked on external evidence

What games must continue to ship? Which client/server protocols and deployed versions exist? Which platforms have committed users? Which proprietary SDKs may be distributed? What real content corpus and renderer captures can be tested? What performance budget and voice/network latency matter? Who will maintain Windows, Linux, Apple, Android and Web releases?
