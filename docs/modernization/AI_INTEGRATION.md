# AI-native creation and automation

AI support is optional tooling, not a runtime dependency of games. Users choose a local or remote model endpoint and see exactly what data leaves the machine. Provider-neutral interfaces can support OpenAI-compatible APIs, Ollama and llama.cpp server endpoints; compatibility should be tested per feature and not assumed from the label.

## Editor capability model

Expose narrow typed operations: inspect project/asset metadata; search documentation; generate a draft scene/material/script into a preview; validate and diff; and apply changes only after approval. No arbitrary shell, unrestricted filesystem, silent publishing, credential exposure or production server mutation. Writes go to a staging workspace with undo and a visible diff. Generated scripts run in a sandbox or are never executed automatically.

## MCP boundary

An MCP server may expose editor tools through a separate local process and explicit schemas. Current MCP tool guidance recommends a human ability to deny, clear tool invocation indicators and confirmations: https://modelcontextprotocol.io/specification/2026-07-28/server/tools. If HTTP authorization is used, follow its OAuth/scoping rules: https://modelcontextprotocol.io/specification/2026-07-28/basic/authorization. Review MCP security guidance for SSRF, token forwarding, and compromised tools: https://modelcontextprotocol.io/docs/2026-07-28/tutorials/security/security_best_practices.

## Provider architecture

`IModelProvider` handles text/tool-call streaming and cancellation; `IToolRegistry` publishes JSON-schema validated, versioned commands; `PolicyBroker` checks allowlist, capability, workspace root and user confirmation; `AuditLog` stores redacted actions/results. Model adapters own endpoint-specific format conversion. Secrets live in OS credential storage, never project files or prompts. Local models use loopback-only endpoint by default. Remote calls disclose selected project context and redact paths/tokens.

## Acceptance

Offline app remains fully usable; user-configured provider smoke tests pass; tool schemas reject malformed/oversized arguments; write tools show preview and require approval; read tools are scoped; cancellation and audit logs work; endpoint URLs cannot access unintended local/network resources; tests use fake providers and synthetic assets.
