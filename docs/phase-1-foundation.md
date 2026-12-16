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
in-memory queue. Jobs and results are not persisted across coordinator
restarts.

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
- Asynchronous I/O, gRPC/Protobuf evaluation, and production deployment.
- A performance benchmark harness; current tests validate behavior, not
  throughput, latency, or speedup.
- Validation at 1,000 nodes or commercially viable operation.

Before using this protocol beyond local demonstrations, add transport
security, persistence, limits and observability, and perform load,
fault-injection, and operational testing.
