# Development Guidelines

## Workflow

- Start from `develop` or a named feature branch.
- Keep pull requests focused on one issue or architectural change.
- Run targeted tests before opening a pull request.
- Document protocol and architectural decisions.
- Separate prototype behavior from production requirements.

## Branch Naming

```text
main
develop
feature/KOS-001-monorepo
feature/KOS-004-tcp-client
feature/KOS-014-heartbeat
fix/KOS-025-node-timeout
```

## Commit Convention

```text
feat(node): implement hardware detection
feat(scheduler): add round-robin scheduling
fix(agent): handle heartbeat timeout
test(coordinator): add registration tests
docs(architecture): update system design
```

## C++ Guidelines

- Target C++23 and CMake.
- Use RAII and smart pointers.
- Keep protocol types and validation centralized.
- Use bounded frames and explicit limits.
- Prefer scoped error types over unstructured string error.
- Use GoogleTest for unit and integration behavior.
- Run sanitizer and debugging tools for networking changes.

## Java Guidelines

- Use Spring Boot and Maven.
- Keep HTTP, persistence, and scheduling concerns separated.
- Use JPA migrations and explicit SQL where needed.
- Add JUnit and integration tests.
- Use Testcontainers for PostgreSQL, RabbitMQ, or Redis integration tests.

## Testing Expectations

- Protocol parsing has malformed and boundary cases.
- Network tests cover reconnection and concurrent clients.
- Job tests cover retry, timeout, cancellation, and duplicate effects.
- Scheduler tests cover eligibility and deterministic selection.
- Security tests cover authentication and authorization boundaries.
- Performance tests report setup, repetitions, and hardware.

## Documentation

Update architecture and API documentation when behavior changes. Each nontrivial
technical decision should receive an architecture decision record or an
equivalent dated design note.

## Time Allocation

At 20 hours per week:

- 12 hours implementation
- 5 hours structured learning
- 3 hours testing, debugging, and documentation

Learning should produce a repository artifact rather than remain tutorial-only.