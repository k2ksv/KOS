# Architecture Decision Records

Architecture decisions that materially affect protocol, durability, scaling,
security, or operations should be recorded as ADRs.

## Existing Records

- [Length-prefixed JSON framing](../../adr/0001-length-prefixed-json.md)
- [Thread-per-client server model](../../adr/0002-thread-per-client.md)

## Planned Decisions

- Persistent job storage
- Public HTTP API framework
- gRPC and Protobuf ownership
- Redis and RabbitMQ topology
- Node trust and revocation
- Model artifact distribution
- Streaming protocol
- Retry and idempotency policy
- Control-plane service boundaries
- Model execution runtime

## ADR Format

Each record should contain:

- Status
- Context
- Decision
- Rationale
- Consequences
- Alternatives considered
- Exit conditions or follow-up work