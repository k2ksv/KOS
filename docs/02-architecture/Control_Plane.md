# Control Plane

## Responsibility

The control plane is the management and orchestration layer of KOS. It owns
network state, customer and provider identity, model metadata, job lifecycle,
node eligibility, scheduling policy, usage, billing, and operational visibility.

## Primary Technology

- Java 21+
- Spring Boot
- PostgreSQL
- Redis
- RabbitMQ
- gRPC and Protocol Buffers for internal node communication

## Major Services or Modules

### API Gateway

Authenticates customers, validates requests, applies rate limits, routes
requests, streams responses, and emits usage events.

### Identity Service

Manages organizations, users, API keys, provider accounts, roles, and secrets.

### Node Registry

Stores registered nodes, declared resources, trust class, availability,
heartbeats, and health state.

### Model Registry

Stores model metadata, versions, artifact locations, checksums, hardware
requirements, and license status.

### Job Manager

Creates jobs, queues work, tracks attempts, handles retries and cancellation,
prevents duplicate effects, and records final outcomes.

### Scheduler

Filters nodes by model, VRAM, availability, region, trust level, load, and
customer constraints. It ranks eligible nodes using a deterministic policy
that evolves from round robin to resource-, cost-, and reliability-aware
scoring.

### Billing Engine

Converts usage records into customer charges and provider earnings. The initial
design uses prepaid credits and auditable ledger entries before external
payment-provider integration.

### Monitoring and Operations

Exposes health, metrics, traces, logs, alerts, and administrative state.

## Durable State

PostgreSQL is authoritative for users, nodes, models, jobs, attempts, usage,
invoices, payouts, and audit records. Redis is not a durable source of truth.
RabbitMQ is a transport for asynchronous work and events.

## Consistency Rules

- Registration and heartbeat updates must be atomic with the latest heartbeat
  timestamp.
- A job transition should occur through a single state transition function.
- A node attempt must be associated with one job and one idempotency key.
- Usage records must be immutable after aggregation.
- Financial calculations must be auditable and reproducible.

## Evolution

During early development, scheduling and backend modules may remain in one
Spring application. Split services only when independent deployment,
ownership, scaling, or reliability requires separation.

## Implemented v0.1.0 Slice

The repository now includes a Spring Boot Coordinator, a PostgreSQL node
registry with Flyway migrations, and gRPC registration and heartbeat methods.
Read-only HTTP endpoints expose registered node inventory. The service and
gRPC listener bind to loopback by default; production TLS, node identity
credentials, and customer-facing inference endpoints are not implemented.