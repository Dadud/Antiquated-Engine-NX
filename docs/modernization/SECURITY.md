# Security baseline and plan

## TLS verification status

`GameCommon/HTTP/HTTPFetchCurl.cpp` previously disabled `CURLOPT_SSL_VERIFYPEER`. The `dev` implementation now enables peer verification, verifies the hostname with `CURLOPT_SSL_VERIFYHOST=2`, and requests the native Windows CA store. Deployments may provide an additional PEM CA bundle with `ANTIQUE_HTTP_CA_BUNDLE`; verification remains enabled. Certificate verification failures preserve the existing `-3` callback result. A local TLS integration test exercises trusted CA, untrusted CA, and hostname mismatch cases. curl documents that disabling peer verification permits impersonation and MITM: https://curl.se/libcurl/c/CURLOPT_SSL_VERIFYPEER.html.

## Review targets

- Bounds and lifetime in HTTP fixed arrays, callback queues, filenames and response buffers; check write return values and decompressed sizes.
- UIX raw pointers, fixed text buffers, format string handling, stale focus/child lists and texture ownership.
- ATM/world parser integer overflow, malformed chunk bounds, path traversal, zip bombs, and unknown required features.
- External process/tool invocation and editor/model-generated scripts.
- Secrets in logs/configs and remote AI endpoint SSRF/token leakage.
- Third-party binary provenance, CVE tracking, update policy and shipped DLL search paths.

The Linux `CodeUtilLinux` slice now allocates folder-copy paths to their measured lengths rather than writing into fixed 256-byte arrays, and `SysPanicIf` bounds `vsnprintf` output and treats the formatted message as data. The CTest smoke case exercises copying from a path longer than 256 bytes and formats percent characters; this does not audit other Unix or Windows path-handling code.

## Release requirements

Threat model assets, update server, LAN/Internet peers, plug-ins/tools and model providers. Add parser fuzzers and malformed corpora; ASan/UBSan where supported; TLS integration tests; dependency SBOM; security-focused code review; release builds fail closed on invalid TLS. Redact credentials and response payloads by default. Document local network/listening behavior and consent.
