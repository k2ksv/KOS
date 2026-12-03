# Phase 1 — Foundations

## Goal

Build a small, testable Linux networking foundation for the distributed
inference prototype. This is an architectural validation exercise, not a
commitment to 1,000 active machines, paying customers, or profitability.

## Implemented structure

- `inference-core/src/main.cpp` — existing model-loading and inference example.
- `inference-core/src/node_main.cpp` — server/client command-line entry point.
- `inference-core/src/framing.cpp` — TCP socket helpers and bounded message
  framing.
- `inference-core/src/node_server.cpp` — multi-client node server.
- `inference-core/src/node_client.cpp` — heartbeat client with reconnect.
- `inference-core/tests/network_tests.cpp` — CTest-based protocol and
  integration tests.
- `docs/adr/` — decisions on framing and connection concurrency.

## Protocol v1

TCP is a byte stream, so every message uses a four-byte unsigned
big-endian length followed by a UTF-8 JSON object. Empty messages and frames
larger than 64 KiB are rejected. Each object has a protocol `version`, `type`,
and `node_id`.

The connection begins with `hello` / `hello_ack`. The client then sends
`heartbeat` messages with an increasing sequence number and expects a matching
`heartbeat_ack`. A session is closed if a malformed or unsupported message is
received. Node identifiers are 1-64 ASCII letters, digits, dots, underscores,
or hyphens, beginning with a letter or digit.

The server accepts up to 64 concurrent client connections. Socket operations
have a five-second timeout. The client retries transport failures with
exponential backoff capped at two seconds and repeats the handshake after
reconnecting. A heartbeat whose acknowledgement was lost may be retried; this
prototype does not provide exactly-once processing.

## Exit gate

Run `ctest --test-dir build --output-on-failure`. The integration test holds
four clients open concurrently, exchanges heartbeats, disconnects one, and
successfully reconnects it. A separate client test restarts the server while
heartbeats are in flight and verifies that the client reconnects and completes
its remaining heartbeats. The framing tests cover split writes, consecutive
frames, oversized frames, and truncated headers. This validates the current
prototype contract; it is not a load or production reliability benchmark.

## Explicitly out of scope

- TLS, authentication, authorization, or exposure to untrusted networks.
- Durable node identity, membership registry, or duplicate-identity policy.
- In-flight inference requests, retries with idempotency, and exactly-once
  semantics.
- Asynchronous I/O, gRPC/Protobuf evaluation, orchestration, service discovery,
  and production deployment.
- A performance benchmark harness; current tests validate behavior, not
  throughput or latency.
- Validation at 1,000 nodes or commercially viable operation.

Before using this protocol beyond local/trusted-network experiments, decide
whether to replace it with gRPC or add transport security, define request
semantics, and perform load, fault-injection, and operational testing.
