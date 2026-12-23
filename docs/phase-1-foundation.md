# Phase 1 — Networking and Inference Demo Foundation

## Goal

Build a small, testable Linux networking and inference prototype. A
coordinator distributes rows from a linear-regression batch to worker
processes and aggregates their predictions. This validates an end-to-end
demonstration; it is not a production service or a commitment to 1,000 active
machines, paying customers, or profitability.

## Implemented structure

- `inference-core/src/inference.cpp` — validated linear model loading and
  prediction.
- `inference-core/src/node_main.cpp` — server, client, and worker command-line
  entry point.
- `inference-core/src/framing.cpp` — TCP socket helpers and bounded message
  framing.
- `inference-core/src/node_server.cpp` — multi-client coordinator, task queue,
  worker registration, and result aggregation.
- `inference-core/src/inference_worker.cpp` — worker polling, inference, and
  reconnect.
- `inference-core/src/web_demo.cpp` and `inference-core/web/index.html` — local
  job submission and progress page.
- `inference-core/tests/network_tests.cpp` — CTest-based protocol and
  inference integration tests.
- `docs/adr/` — decisions on framing and connection concurrency.

## Protocol v1

TCP is a byte stream, so every message uses a four-byte unsigned
big-endian length followed by a UTF-8 JSON object. Empty messages and frames
larger than 64 KiB are rejected. Each object has a protocol `version`, `type`,
and `node_id`.

The connection begins with `hello` / `hello_ack`. A regular node can exchange
`heartbeat` / `heartbeat_ack` messages. A worker identifies itself with
`role: worker` and a `model_id`, then polls with `request_task`. The coordinator
replies with `idle` or an `infer_task` containing a job ID, row index, and
features. The worker returns a `task_result` containing a prediction or an
error, and the coordinator replies with `task_result_ack`.

A session is closed if a malformed or unsupported message is received. Node
and model identifiers are 1-64 ASCII letters, digits, dots, underscores, or
hyphens, beginning with a letter or digit. The model file is loaded locally by
each worker; model weights are not transmitted.

The server accepts up to 64 concurrent client connections. Socket operations
have a five-second timeout. Clients and workers retry transport failures with
exponential backoff capped at two seconds and repeat the handshake after
reconnecting. A disconnected worker's unfinished row is returned to the
in-memory queue. Jobs and inference results are not persisted across
coordinator restarts.

## Distributed Node Registration v0.1.0

The separate Coordinator service implements the first persisted control-plane
slice:

- Shared Protocol Buffers/gRPC methods register node identity and hardware
  inventory and accept periodic heartbeats.
- The Spring Boot Coordinator stores node state in PostgreSQL using Flyway
  migrations and exposes read-only HTTP inventory endpoints.
- A C++ Node Agent detects host, OS, CPU, memory, and available NVIDIA GPU
  details. It retries transient registration and heartbeat transport failures
  with exponential backoff capped at two seconds.
- Nodes are marked offline when heartbeats exceed the configured timeout.

The v0.1.0 agent/control-plane path is distinct from the original TCP
inference-demo coordinator. It does not persist inference jobs, schedule
inference, authenticate nodes, or provide encrypted transport. Default
listeners bind to loopback; do not expose them to untrusted networks.

The browser API accepts batches of 1-64 rows, with 1-64 numeric features per
row. The included `lin-reg-v1` model expects three features. Worker polling
uses round-robin turns so connected workers share queued rows.

## Exit gate

Run `ctest --test-dir inference-core/build --output-on-failure`. Tests cover
framing, four concurrent heartbeat clients, reconnect after a server restart,
model validation, and two workers distributing a batch whose predictions are
checked against local inference. This validates the current prototype
contract; it is not a load or production reliability benchmark.

## Explicitly out of scope

- TLS, authentication, authorization, or exposure to untrusted networks.
- Persistent jobs/results, durable worker membership, or recovery after a
  coordinator restart.
- Model registry/distribution, GPU execution, model parallelism, or inference
  frameworks beyond the included linear-regression example.
- Exactly-once execution, production scheduling, autoscaling, or service
  discovery.
- Integration of the v0.1.0 PostgreSQL registry with the TCP inference-demo
  coordinator.
- Production deployment, node authentication, and TLS/mTLS.
- A performance benchmark harness; current tests validate behavior, not
  throughput, latency, or speedup.
- Validation at 1,000 nodes or commercially viable operation.

Before using this protocol beyond local demonstrations, add transport
security, persistence, limits and observability, and perform load,
fault-injection, and operational testing.
