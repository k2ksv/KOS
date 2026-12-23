# Database Design

## Database

PostgreSQL is the initial durable database. Redis supports temporary state,
and RabbitMQ carries asynchronous work.

## Core Tables

| Table | Purpose |
|---|---|
| users | Customer and operator accounts |
| organizations | Business accounts |
| api_keys | API authentication and revocation |
| providers | Compute provider accounts |
| nodes | Registered machines |
| node_resources | Hardware inventory snapshots |
| node_heartbeats | Health and availability history |
| models | Model registrations |
| model_versions | Version, format, requirements, and artifact metadata |
| jobs | Inference requests |
| job_attempts | One execution attempt per retry |
| usage_records | Resource and token consumption |
| invoices | Customer billing |
| payouts | Provider compensation |
| audit_logs | Security and activity records |

## Essential Relationships

- An organization owns users and API keys.
- A provider owns nodes.
- A node has resource snapshots and heartbeat history.
- A model has multiple versions.
- A job references a model version and customer.
- A job has one or more attempts.
- Usage records reference jobs and attempts.
- Invoices reference usage or prepaid-credit ledger entries.
- Payouts reference provider usage or auditable earnings.

## Node State

The current node row should store status derived from heartbeats and explicit
administrative state. Historical heartbeats remain append-only for operational
analysis.

## Job State

Job state transitions must be explicit and auditable:

```text
SUBMITTED -> QUEUE -> SCHEDULED -> RUNNING -> COMPLETED
                                      -> FAILED
                                      -> RETRYING
                                      -> CANCELLED
```

## Indexes

Initial indexes should include:

- node status and region
- node provider
- heartbeat node and timestamp
- job customer and state
- job model and state
- attempt job and state
- usage customer and time
- usage provider and time
- audit actor and time

## Data Guarantees

PostgreSQL remains the source of truth. Redis must not contain the only copy
of a job or usage record. Usage and financial values need immutable append-only
records and deterministic aggregation.