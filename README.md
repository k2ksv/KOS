# KOS — Distributed AI Inference Platform

A distributed inference platform prototype. The C++ inference executable and
Phase 1 TCP node prototype are implemented; orchestration and production
deployment are future work.

## Repository structure

```text
inference-core/
  include/kos/       Protocol, framing, client, and server interfaces
  src/               Inference executable and TCP node implementation
  tests/             Network protocol and integration tests
  CMakeLists.txt     C++23 build and CTest configuration
docs/
  adr/               Architecture decision records
  phase-1-foundation.md
models/              Model weight files
```

## Build and test

Requires CMake 3.20+, a C++23 compiler, and Linux POSIX socket APIs.

```sh
cmake -S inference-core -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The existing inference executable remains available as `build/infer`.

## Run the Phase 1 node prototype

Start a server on loopback:

```sh
build/kos-node server 127.0.0.1 9000 node-a
```

In another terminal, send five heartbeats:

```sh
build/kos-node client 127.0.0.1 9000 node-b 5
```

Omit the heartbeat count to keep the client running. It reconnects with
exponential backoff if the connection is lost. Bind to a specific interface;
the protocol does not provide TLS or authentication and should only be used
on a trusted network.

## Status
Phase 1 foundation: TCP framing, multi-client server, node identity,
heartbeats, reconnecting client, and integration tests. See
[`docs/phase-1-foundation.md`](docs/phase-1-foundation.md) and the ADRs for
scope and limitations.