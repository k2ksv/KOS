# Technology Stack

## Essential Languages

| Language | Purpose |
|---|---|
| C++23 | Node Agent and systems programming |
| Java | Spring Boot control plane |
| Python | AI tooling and benchmarks |
| SQL | PostgreSQL database operations |
| Bash | Linux automation |

Later languages include TypeScript and React/Next.js for dashboards. CUDA C++
is used only for GPU-specific optimization.

## Frameworks and Infrastructure

| Technology | Purpose |
|---|---|
| Spring Boot | Control-plane APIs |
| CMake/Ninja | C++ build |
| Maven | Java build |
| gRPC | Internal service communication |
| Protocol Buffers | Internal schemas |
| PostgreSQL | Durable state |
| Redis | Cache and temporary state |
| RabbitMQ | Async messaging |
| Docker | Containerization |
| Docker Compose | Local infrastructure |
| llama.cpp | Initial inference |
| vLLM | Later managed inference |
| Prometheus/Grafana | Metrics and dashboards |
| OpenTelemetry | Tracing |
| GitHub Actions | CI/CD |
| Kubernetes | Future orchestration |
| Terraform | Future infrastructure provisioning |
| React/Next.js | Dashboards |

## Development Tools

Ubuntu, WSL2, VS Code, Neovim, Git, GitHub, GDB, Valgrind, GoogleTest,
JUnit, Mockito, Testcontainers, Bruno/Postman, clang-format, clang-tidy,
AddressSanitizer, ThreadSanitizer, Wireshark, and k6.

## Selection Rules

Prefer a stable technology that solves the current phase. Do not introduce
Kubernetes, distributed consensus, or custom storage before a smaller
implementation has demonstrated the requirement.