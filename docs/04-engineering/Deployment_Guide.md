# Deployment Guide

## Requirements

The C++ Node Agent and demo run on Linux or WSL2. The Coordinator uses Java
21+, Maven, gRPC Java, Protocol Buffers, and PostgreSQL. Native builds require
CMake 3.20+, a C++23 compiler, gRPC C++ development packages, and Protobuf.

```sh
sudo apt-get install libgrpc++-dev libprotobuf-dev protobuf-compiler protobuf-compiler-grpc
cmake -S inference-core -B inference-core/build
cmake --build inference-core/build
ctest --test-dir inference-core/build --output-on-failure
```

## Run the v0.1.0 Coordinator

Start the local PostgreSQL database:

```sh
docker compose up -d postgres
```

Start the Spring Boot Coordinator:

```sh
cd coordinator
mvn spring-boot:run
```

Flyway applies the schema migration at startup. The gRPC endpoint listens on
`127.0.0.1:9090`; the read-only HTTP API listens on `127.0.0.1:8080`.

Run a node agent from the repository root:

```sh
./inference-core/build/kos-node agent localhost:9090 node-a
```

The agent reports hostname, OS, CPU, memory, and NVIDIA GPU inventory where
available, then sends a heartbeat every five seconds. Check registered nodes:

```sh
curl http://localhost:8080/api/v1/nodes
curl http://localhost:8080/api/v1/nodes/node-a
curl http://localhost:8080/actuator/health
```

Both server endpoints bind to loopback by default. To connect a second machine,
set `KOS_GRPC_HOST` and `KOS_HTTP_HOST` to a trusted interface and configure
the agent address accordingly. This release has no TLS or node authentication;
only use a trusted network and change the default development database password.
Stop the application with Ctrl+C and stop PostgreSQL with `docker compose down`.

Run Coordinator integration tests against an in-memory H2 database:

```sh
cd coordinator
mvn test
```

## Existing TCP Prototype

Start the local heartbeat server:

```sh
./inference-core/build/kos-node server 127.0.0.1 9000 node-a
./inference-core/build/kos-node client 127.0.0.1 9000 node-b 5
```

Start the local distributed inference demo:

```sh
./inference-core/build/kos-web-demo
```

Then open `http://127.0.0.1:8081`.

## Prototype Security Constraints

The current protocol has no TLS or authentication. Use loopback or a trusted
network only. Do not expose it to the public internet.

## Future Deployment Stages

### Local Development

- Docker Compose
- PostgreSQL
- Redis
- RabbitMQ
- Spring Boot Coordinator
- C++ Node Agent

### Controlled Beta

- Private network boundaries
- TLS/mTLS
- Signed images and model artifacts
- Metrics and logs
- Database migrations
- Secret management
- Automated backup and restore testing

### Production

- Regional services
- Managed PostgreSQL
- Autoscaling only after service limits are measured
- Container orchestration
- Canary deployment
- Automated rollbacks
- Disaster recovery
- Cost and capacity monitoring

## Release Gates

A release must pass automated tests, integration tests, security checks, a
documented migration plan, observability checks, and rollback validation.