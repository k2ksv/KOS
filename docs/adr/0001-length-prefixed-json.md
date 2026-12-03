# ADR 0001: Length-prefixed JSON over TCP for Phase 1

- Status: Accepted for the Phase 1 prototype
- Date: 2026-12-03

## Context

TCP provides a reliable byte stream, not message boundaries. The Phase 1
prototype needs a small transport that makes framing, partial reads, and
connection recovery visible and testable before selecting a production RPC
stack.

## Decision

Use a four-byte unsigned big-endian length followed by a UTF-8 JSON message.
Reject empty frames and frames larger than 64 KiB. Include a protocol version,
message type, and node identity in every message.

## Consequences

- The framing layer is independent of TCP packet boundaries.
- JSON is easy to inspect during early development but is not the final
  performance or compatibility choice.
- This is a prototype protocol, not a promise to retain a custom wire format.
- Revisit the decision before production; gRPC/Protobuf remains an option.
