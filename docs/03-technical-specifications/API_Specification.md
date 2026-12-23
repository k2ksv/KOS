# API Specification

## Public API

The public API should follow OpenAI-compatible conventions where practical.

### Planned Endpoints

| Method | Endpoint | Purpose |
|---|---|---|
| POST | `/v1/chat/completions` | Chat completion |
| POST | `/v1/completions` | Text completion |
| POST | `/v1/embeddings` | Embeddings |
| GET | `/v1/models` | List available models |
| GET | `/v1/usage` | Query usage |
| POST | `/v1/api-keys` | Create API key |
| DELETE | `/v1/api-keys/{id}` | Revoke API key |
| GET | `/api/v1/nodes` | List nodes |
| GET | `/api/v1/nodes/{id}` | Get node state |
| POST | `/api/v1/jobs` | Submit a job |
| GET | `/api/v1/jobs/{id}` | Get job state |

## Node gRPC API (v0.1.0)

The shared contract is defined in [`proto/node.proto`](../../proto/node.proto).
The Coordinator implements:

- `RegisterNode`: validates the node ID and resource inventory, then
  idempotently creates or refreshes the durable registration.
- `Heartbeat`: refreshes last-seen time and availability for a registered node.
  An unknown node receives `NOT_FOUND`; invalid input receives
  `INVALID_ARGUMENT`.

The Coordinator exposes read-only HTTP endpoints at
`GET /api/v1/nodes` and `GET /api/v1/nodes/{nodeId}`. The current service uses
plaintext gRPC on a loopback-only listener by default; production TLS and node
authentication remain outstanding security work.

## Authentication

Customer requests use bearer API keys. Internal node communication requires
node identity and cryptographic authentication, and production deployments
should use mTLS.

## Chat Completion Example

```json
{
  "model": "kos-llama",
  "messages": [
    {"role": "user", "content": "Explain quantum computing."}
  ],
  "stream": true
}
```

## Error Format

Errors should contain a stable code, a human-readable message, a request ID,
and retry guidance.

```json
{
  "error": {
    "code": "NODE_UNAVAILABLE",
    "message": "No eligible node is available for the requested model.",
    "request_id": "req_123",
    "retryable": true
  }
}
```

## Job States

`SUBMITTED`, `QUEUED`, `SCHEDULED`, `RUNNING`, `COMPLETED`, `FAILED`,
`RETRYING`, and `CANCELLED`.

## Idempotency

Mutating job submission endpoints accept an idempotency key. Repeated requests
with the same key and payload must not create duplicate execution effects.

## Streaming

Streaming endpoints use newline-delimited or server-sent events, depending on
the protocol chosen. The public API should expose token content, usage after
completion, and a clear terminal event.

## Rate Limits

Limit behavior is defined by API key, organization, model, region, and node
capacity. Responses should include standard remaining/reset metadata.

## Current Implementation Note

The repository's browser demo is not the public inference API. The current
in-memory protocol accepts JSON frames and distributes rows from a linear
model. Chat-completion endpoints and job submission remain future work.