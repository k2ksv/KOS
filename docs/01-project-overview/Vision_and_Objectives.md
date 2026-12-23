# Vision and Objectives

## Vision

Build a globally accessible, reliable, and economically efficient computing
network for AI workloads.

## Mission

Transform heterogeneous computing resources into a coordinated, secure,
commercially usable AI infrastructure platform.

## Long-term Objective

Enable thousands of nodes to participate in a global network capable of
serving real-world AI workloads.

## Initial Product Objective

Create an API for distributed LLM inference that supports:

- Customer authentication and API keys
- OpenAI-compatible endpoints where practical
- Hardware-aware node selection
- Independent model replicas
- Streaming responses
- Job retry and failure reporting
- Usage metering and billing
- Provider availability and earnings

## Strategic Objectives

1. **Validate distributed inference** with a reliable two-machine prototype.
2. **Validate node operations** through registration, heartbeats, and failure
   recovery.
3. **Validate the developer experience** with a stable and documented API.
4. **Validate economics** with cost-per-token and provider-profit benchmarks.
5. **Validate customer demand** through interviews and private beta usage.
6. **Expand safely** only after reliability and security gates are met.

## Scope Boundaries

Tensor parallelism, distributed model training, consensus-based control-plane
replication, and geographic scaling beyond small regional deployments are
future research topics. They must not delay the initial inference MVP.

## Success Criteria

The project is successful when it can deliver a measurable inference request
through an authenticated API to a registered worker and return the result with
usage and cost metrics. Commercial success additionally requires repeat
customers, reliable providers, and economically viable gross margin.