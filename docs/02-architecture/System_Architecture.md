# System Architecture

## Overview

KOS separates control responsibilities from workload execution.

```text
Client applications
  |
  v
API Gateway
  |
  v
+------------------------------ Control Plane ------------------------------+
| Identity | Node Registry | Model Registry | Job Manager | Scheduler      |
| Billing  | Usage Metering | Monitoring    | Operations  | Administration |
+---------------------------------|-----------------------------------------+
                                  |
                     PostgreSQL | Redis | RabbitMQ
                                  |
                                  v
+------------------------------ Data Plane ---------------------------------+
| Managed Nodes | Verified Community Nodes | Enterprise Nodes               |
| C++ Agent | Inference Runtime | Local Model Cache | Resource Reporting    |
+---------------------------------------------------------------------------+
```

## Architectural Principles

- PostgreSQL is the durable source of truth.
- Redis holds temporary state and cache data.
- RabbitMQ carries asynchronous workload and event messages.
- Nodes execute only jobs assigned and authorized by the control plane.
- Model replicas are preferred over model splitting in the initial platform.
- The control plane remains stateless where practical.
- Streaming responses and usage accounting remain observable.

## Control Plane

The control plane manages identity, node membership, jobs, model metadata,
scheduling, metering, billing, and operations. Its primary implementation
technology is Java 21+ with Spring Boot.

## Data Plane

The data plane is the set of machines that execute inference. Each machine runs
a C++23 Node Agent and an inference runtime. The initial runtime is llama.cpp,
with vLLM considered for later managed deployment.

## Request Lifecycle

1. Authenticate and validate.
2. Create a persistent job.
3. Select eligible nodes.
4. Assign an attempt.
5. Execute inference.
6. Stream or collect the result.
7. Record usage and outcome.
8. Update billing and provider earnings.

## Failure Model

The system distinguishes transport failure, node timeout, model loading failure,
execution failure, and control-plane failure. Each attempt is recorded with
timestamps and a bounded error category. Retries use idempotency keys and
policy limits.

## Trust Boundaries

Public API traffic, the control plane, internal infrastructure, community
nodes, managed nodes, and enterprise clusters are separate trust domains.
Cross-boundary communication requires authentication and, for production
internal traffic, mTLS or an equivalent secure mechanism.

## Evolution

The initial prototype uses direct TCP. The production direction adds
Spring APIs, gRPC/Protobuf contracts, queues, durable state, container
isolation, observability, and deployment automation. Advanced distributed
storage and consensus are isolated research work and do not block the
commercial MVP.