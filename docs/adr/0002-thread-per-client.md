# ADR 0002: Thread-per-client for the Phase 1 server

- Status: Accepted for the Phase 1 prototype
- Date: 2026-12-03

## Context

The server must demonstrate simultaneous clients without introducing an
asynchronous runtime before the protocol and lifecycle behavior are understood.

## Decision

Use one worker thread per connected client, with a hard limit of 64 active
workers and five-second socket I/O timeouts. The accept loop remains available
while clients exchange messages independently.

## Consequences

- The concurrency model is simple to inspect and test at small scale.
- Thread-per-client is not a claim of scalability to 1,000 nodes.
- Revisit this decision after measuring connection count, memory use, and
  throughput; an event loop or managed thread pool may be more appropriate.
