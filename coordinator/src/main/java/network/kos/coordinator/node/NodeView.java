package network.kos.coordinator.node;

import java.time.Instant;

public record NodeView(
        String nodeId,
        String hostname,
        String osName,
        String agentVersion,
        int cpuCores,
        long memoryBytes,
        String gpuName,
        long gpuVramBytes,
        NodeStatus status,
        boolean available,
        Instant registeredAt,
        Instant lastHeartbeatAt) {

    static NodeView from(ComputeNode node) {
        return new NodeView(
                node.getNodeId(),
                node.getHostname(),
                node.getOsName(),
                node.getAgentVersion(),
                node.getCpuCores(),
                node.getMemoryBytes(),
                node.getGpuName(),
                node.getGpuVramBytes(),
                node.getStatus(),
                node.isAvailable(),
                node.getRegisteredAt(),
                node.getLastHeartbeatAt());
    }
}
