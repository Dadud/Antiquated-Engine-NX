# Networking and transport

## Current state

`GameCommon/HTTP` wraps curl with a single worker/easy-handle path and main-thread callback pumping. `HTTPFetchCurl.cpp` enables peer and hostname verification, requests the native Windows CA store, accepts an optional PEM bundle through `ANTIQUE_HTTP_CA_BUNDLE`, and maps certificate verification errors to the existing `-3` callback result. The local Windows TLS probe covers a trusted local CA, an untrusted CA, hostname mismatch, response bounds, public request validation, allocation failure and queue exhaustion. It does not yet cover expired certificates, file-write failures, cancellation or concurrent stress.

The request layer still has one worker and a fixed array of 16 request slots. Queue metadata and request state are shared between the worker and `HTTPUpdate` without synchronization. The new pointer-width `SysCreateThreadEx`/`SysJoinThread` path makes Windows/Linux shutdown wait for the worker and resets the kill flag on reinitialization; Marmalade retains a legacy sleep because its checked-in adapter has no verified join operation. Required-allocation failures and queue exhaustion return `0` without a callback, but the API does not distinguish those causes. Scene loading advances serially on completion. Game server source, wire protocol, hosting, authentication and traffic traces are unavailable, so the design must not assume MMO protocol semantics.

## Target seams

- Separate transport, request policy, response body sink and callback scheduler.
- Use bounded concurrency, cancellation, retry/backoff policy, per-request timeouts, checked writes and explicit lifetime ownership.
- Keep native trust roots and hostname verification on by default; allow additive CA bundles for managed/test deployments without an insecure mode.
- Add asynchronous filesystem and asset service independently of HTTP. Keep app callback adapters for legacy callers.
- Model network events/messages separately from simulation state. Version and document any wire protocol only with access to real clients/servers.

## Candidate libraries

| Use | Candidate | Tradeoff |
|---|---|---|
| Reliable UDP | ENet | Small and MIT; application owns auth, encryption, congestion policy and protocol. https://github.com/lsalzman/enet |
| Peer/relay data | libdatachannel | WebRTC/native-browser direction; heavier ICE/TLS/SCTP dependencies and MPL-2.0 obligations. https://github.com/paullouisageneau/libdatachannel |
| Steam adapter | `ISteamNetworkingSockets` | Authenticated/encrypted and relay options within Steamworks ecosystem; must remain optional and SDK/license-coupled. https://partner.steamgames.com/doc/api/ISteamNetworkingSockets |
| Existing HTTP | libcurl | Keep behind secure wrapper; inventory exact prebuilt binaries and CA behavior before distribution. |

## Acceptance

TLS tests reject invalid, expired, wrong-host and untrusted certificates; local test CA succeeds. Short writes, cancellation, timeout, retry and shutdown must be deterministic; callback-thread guarantees must be documented; sanitizer/stress runs must show no races; old caller behavior must be characterized before refactor. Current local TLS evidence covers trusted CA, wrong host and untrusted CA, plus response bounds and input validation only.
