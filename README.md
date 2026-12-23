# KOS Network

KOS Network is a proposed hybrid distributed AI computing platform that aims
to connect company-operated GPU infrastructure with independently operated
machines and provide a unified inference API to developers and businesses.

The initial product is distributed LLM inference. The long-term goal is a
general-purpose, economically sustainable AI computing infrastructure
marketplace for managed, community, and enterprise computing resources.

This repository currently contains a local C++23 prototype. It demonstrates
node communication, task distribution, worker registration, local inference,
and result aggregation. The v0.1.0 node-registration path is also implemented
with a Spring Boot Coordinator, gRPC, and PostgreSQL. KOS is not yet a
production inference service.

## Documentation

- [Complete project blueprint](docs/01-project-overview/KOS_Project_Blueprint.md)
- [Vision and objectives](docs/01-project-overview/Vision_and_Objectives.md)
- [System architecture](docs/02-architecture/System_Architecture.md)
- [Control plane](docs/02-architecture/Control_Plane.md)
- [Data plane](docs/02-architecture/Data_Plane.md)
- [API specification](docs/03-technical-specifications/API_Specification.md)
- [Database design](docs/03-technical-specifications/Database_Design.md)
- [Security design](docs/03-technical-specifications/Security_Design.md)
- [Technology stack](docs/03-technical-specifications/Technology_Stack.md)
- [Development guidelines](docs/04-engineering/Development_Guidelines.md)
- [Deployment guide](docs/04-engineering/Deployment_Guide.md)
- [30-month roadmap](docs/05-roadmap/30_Month_Roadmap.md)
- [Milestones](docs/05-roadmap/Milestones.md)
- [Phase 1 prototype](docs/phase-1-foundation.md)

## Repository structure

```text
inference-core/
  include/kos/       Protocol, framing, client, and server interfaces
  src/               Inference, coordinator, worker, and demo implementations
  web/               Local batch-inference demo page
  tests/             Network and distributed inference integration tests
  CMakeLists.txt     C++23 build and CTest configuration
coordinator/         Spring Boot Coordinator and PostgreSQL node registry
proto/               Shared gRPC and Protocol Buffers contracts
docs/
  01-project-overview/
  02-architecture/
  03-technical-specifications/
  04-engineering/
  05-roadmap/
  06-research/
  07-decisions/
  adr/
  phase-1-foundation.md
models/              Model weight files
```

## Build and test

Requires CMake 3.20+, a C++23 compiler, Linux POSIX socket APIs, gRPC C++
development packages, Protobuf, Java 21+, Maven, and Docker Compose for the
PostgreSQL-backed Coordinator.

```sh
sudo apt-get install libgrpc++-dev libprotobuf-dev protobuf-compiler protobuf-compiler-grpc
cmake -S inference-core -B inference-core/build
cmake --build inference-core/build
ctest --test-dir inference-core/build --output-on-failure
```

The inference executable is available as `inference-core/build/infer`.

## Distributed node registration (v0.1.0)

Start PostgreSQL and the Spring Boot Coordinator:

```sh
docker compose up -d postgres
cd coordinator
mvn spring-boot:run
```

In another terminal, launch a node agent (default coordinator gRPC address is
`localhost:9090`; default heartbeat interval is five seconds):

```sh
./inference-core/build/kos-node agent localhost:9090 node-a
```

The agent reports hostname, OS, CPU cores, physical memory, and NVIDIA GPU
inventory when the Linux NVIDIA driver exposes it. It then sends heartbeats.
List persisted registrations through the read-only Coordinator API:

```sh
curl http://localhost:8080/api/v1/nodes
curl http://localhost:8080/api/v1/nodes/node-a
```

Check `http://localhost:8080/actuator/health` for service health. Coordinator
HTTP and gRPC bind to loopback by default. To test from another machine, set
`KOS_HTTP_HOST` and `KOS_GRPC_HOST` to a trusted interface and use only a
trusted network; v0.1.0 does not provide TLS or node authentication. Change
the development database password before use beyond a local workstation.
Stop the Coordinator with Ctrl+C and stop the database using
`docker compose down`.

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
result aggregation, and integration tests. The v0.1.0 control-plane slice adds
persisted distributed node registration and liveness monitoring, but it is
not yet connected to inference scheduling. The project does not provide
durable inference jobs, model distribution, autoscaling, benchmarked speedup,
or production security. See [`docs/phase-1-foundation.md`](docs/phase-1-foundation.md)
and the ADRs for the current scope and limitations.