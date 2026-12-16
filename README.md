# KOS — Distributed AI Inference Platform (Prototype)

KOS is a small C++23 prototype that distributes rows from a linear-regression
inference batch across worker processes. A coordinator queues work, workers
load the model and return predictions, and a local browser page displays job
progress and results. The prototype is for local demonstrations; it is not a
production inference service.

## Repository structure

```text
inference-core/
  include/kos/       Protocol, framing, client, and server interfaces
  src/               Inference, coordinator, worker, and demo implementations
  web/               Local batch-inference demo page
  tests/             Network and distributed inference integration tests
  CMakeLists.txt     C++23 build and CTest configuration
docs/
  adr/               Architecture decision records
  phase-1-foundation.md
models/              Model weight files
```

## Build and test

Requires CMake 3.20+, a C++23 compiler, and Linux POSIX socket APIs.

```sh
cmake -S inference-core -B inference-core/build
cmake --build inference-core/build
ctest --test-dir inference-core/build --output-on-failure
```

The inference executable is available as `inference-core/build/infer`.

## Run the Phase 1 node prototype

The basic heartbeat-only node commands are also available. Start a server:

```sh
./inference-core/build/kos-node server 127.0.0.1 9000 node-a
```

In another terminal, send five heartbeats:

```sh
./inference-core/build/kos-node client 127.0.0.1 9000 node-b 5
```

Omit the heartbeat count to keep the client running. It reconnects with
exponential backoff if the connection is lost. Bind to a specific interface;
the protocol does not provide TLS or authentication and should only be used
on a trusted network.

## Distributed inference demo

Start the coordinator in one terminal:

```sh
./inference-core/build/kos-web-demo
```

Start two workers in separate terminals from the repository root:

```sh
./inference-core/build/kos-node worker 127.0.0.1 9000 worker-a models/lin-reg-v1.json
./inference-core/build/kos-node worker 127.0.0.1 9000 worker-b models/lin-reg-v1.json
```

The coordinator owns TCP port `9000`; do not start the standalone heartbeat
server on that port at the same time.

Open <http://127.0.0.1:8081>. The page shows connected workers and lets you
submit a JSON batch of feature rows (three features per row for
`lin-reg-v1`). The coordinator assigns rows to workers, gathers predictions,
and shows which worker handled each row. The page includes a sample batch.

Stop the demo with Ctrl+C in each terminal. Jobs are held in memory and are
lost if the coordinator exits. The coordinator and browser server bind to
loopback; there is no TLS or authentication, so do not expose them to an
untrusted network.

## Status
The prototype demonstrates distributed batch inference across local worker
processes, along with TCP framing, worker registration, task assignment,
result aggregation, and integration tests. It does not provide durable jobs,
model distribution, autoscaling, benchmarked speedup, or production security.
See [`docs/phase-1-foundation.md`](docs/phase-1-foundation.md) and the ADRs for
the current scope and limitations.