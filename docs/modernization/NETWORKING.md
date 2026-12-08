# Networking and transport

## Current state

`GameCommon/HTTP` wraps curl with a single worker/easy-handle path and main-thread callback pumping. TLS peer verification is disabled in `HTTPFetchCurl.cpp`; address this first. Fetch queues use global arrays and volatile state, have fixed limits, and scene loading advances serially on completion. Game server source, wire protocol, hosting, authentication and traffic traces are unavailable, so the design must not assume MMO protocol semantics.

## Target seams

- Separate transport, request policy, response body sink and callback scheduler.
- Use bounded concurrency, cancellation, retry/backoff policy, per-request timeouts, checked writes and explicit lifetime ownership.
- Permit injected certificate policy and test endpoints; use native trust roots by default, hostname verification on, no insecure mode in release builds.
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

TLS tests reject invalid, expired, wrong-host and untrusted certificates; local test CA succeeds; short writes, cancellation, timeout, retry and shutdown are deterministic; callback-thread guarantees are documented; no race under sanitizer/stress runs; old caller behavior is characterized before refactor.
