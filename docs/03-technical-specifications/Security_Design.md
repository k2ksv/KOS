# Security Design

## Security Principles

- Never assume community hardware is trustworthy.
- Authenticate both customers and nodes.
- Apply least privilege to workloads and credentials.
- Encrypt all network traffic in production.
- Verify software and model artifacts.
- Record security-sensitive actions in audit logs.
- Keep secrets out of source control and model prompts.
- Separate public, internal, and infrastructure trust boundaries.

## Trust Levels

| Node Type | Trust | Intended Workloads |
|---|---|---|
| Company-operated | High | Managed and sensitive workloads |
| Enterprise-controlled | High within boundary | Private workloads |
| Verified community | Limited | Approved non-sensitive workloads |
| Unverified community | Low | Testing and restricted workloads |

## Required Controls

- TLS for public and internal network traffic
- mTLS or equivalent cryptographic node authentication
- API keys and role-based access control
- Signed Node Agent updates
- Signed model artifacts and SHA-256 checksums
- Short-lived node credentials where practical
- Container or OS workload isolation
- CPU, memory, storage, network, and execution limits
- Secret management
- Rate limiting and abuse detection
- Audit logs
- Reproducible image and runtime versions

## Community Node Warning

A community operator may be able to observe data processed on their machine.
KOS must not promise confidential inference on untrusted hardware without
appropriate, validated isolation and deployment protections.

## Model Security

Model licenses and redistribution permissions must be checked before deployment.
Registry metadata should include the artifact checksum, format, license, source,
minimum VRAM, and signature status.

## Incident Containment

Compromised or unhealthy nodes should be revoked, quarantined, removed from
scheduling, and inspected. Customer credentials and node credentials must be
rotatable independently.

## Security Release Gate

Before controlled beta:

1. Complete a threat model.
2. Perform dependency and container scanning.
3. Perform authenticated and unauthenticated penetration tests.
4. Test secret rotation and node revocation.
5. Test workload isolation.
6. Verify audit-log coverage.
7. Document privacy and trust limitations.