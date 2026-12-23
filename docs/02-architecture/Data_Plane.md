# Data Plane

## Responsibility

The data plane runs the Node Agent and inference runtime on managed,
community, or enterprise machines.

## Node Agent Responsibilities

- Detect CPU, memory, GPU, VRAM, operating system, and platform capabilities.
- Generate and retain a node identity.
- Authenticate with the control plane.
- Register resource inventory.
- Send heartbeats.
- Receive authorized jobs.
- Download or verify models according to policy.
- Execute inference.
- Stream or submit results.
- Report resource and execution metrics.
- Detect local failures and reconnect to the coordinator.

## Node Lifecycle

```text
Install -> Detect Hardware -> Authenticate -> Register
       -> Ready/Available -> Execute Job -> Report Result
       -> Ready/Available
```

An unavailable or unhealthy node is removed from scheduling eligibility until
it reports a valid heartbeat and resource inventory.

## Initial Runtime

llama.cpp is the initial inference runtime because it supports C/C++
integration, CPU and GPU inference, quantized models, and local experiments.
Future runtimes include vLLM and specialized engines where deployment and
hardware economics justify integration.

## Workload Progression

1. Text generation
2. Chat completions
3. Streaming responses
4. Embeddings
5. Batch inference
6. Specialized inference
7. Multimodal inference

## Model Replication

The initial architecture runs an independent model replica on every eligible
node. KOS does not split a model across geographically distributed personal
machines in the initial product.

## Trust and Isolation

Community nodes may inspect prompts and data visible to the runtime. Therefore,
KOS must classify node trust and avoid routing confidential workloads to
unverified hardware. Managed and enterprise nodes can provide stronger
operational and contractual boundaries.

## Resource Requirements

A model assignment must include at least the minimum VRAM and supported runtime
format. Scheduling may also consider GPU name/class, free VRAM, CPU, RAM,
current load, network region, and node reliability.

## Implemented v0.1.0 Slice

The C++ Node Agent collects hostname, OS release, online CPU cores, and physical
memory. It reads NVIDIA model and VRAM information from the Linux NVIDIA driver
when available; CPU-only nodes report empty GPU metadata. It registers this
inventory over the shared gRPC contract and periodically sends availability
heartbeats. gRPC transport failures use bounded exponential backoff; the
heartbeat monitor marks stale nodes offline.