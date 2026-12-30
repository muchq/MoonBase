# Platform Domain

Core infrastructure, shared services, and foundational libraries.

## APIs

- [**Prom Proxy**](apis/prom_proxy): Proxy service for Prometheus metrics.

## Libraries

- [**Aura**](libs/aura): Serving chain for C++ opal-cpp services (observability, health, rate limiting).
- [**Futility**](libs/futility): Collection of C++ utility libraries (Rate Limiter, Cache, Otel, etc.).
- [**Mucks**](libs/mucks): Lightweight HTTP router wrapper for Go with middleware support.
- [**Server Pal**](libs/server_pal): Rust HTTP server utilities.
- [**mist_pal**](libs/mist_pal): Gleam HTTP server utilities on mist.
- [**HTTP Client**](libs/http_client): Shared HTTP client utilities.
- [**Logging**](libs/logging): Common logging infrastructure.
- [**caddylog**](libs/caddylog): Caddy access-log lines and the bounded agent, probe, method and route vocabulary (Rust). The agent, probe and method lists are pinned equal to the stats service's; the routes are pinned to the Caddyfile's `path` matchers.
- [**JSON**](libs/json): JSON processing utilities.
