package network.kos.coordinator.node;

import jakarta.persistence.Column;
import jakarta.persistence.Entity;
import jakarta.persistence.EnumType;
import jakarta.persistence.Enumerated;
import jakarta.persistence.Id;
import jakarta.persistence.Table;
import jakarta.persistence.Version;
import java.time.Instant;

@Entity
@Table(name = "kos_nodes")
public class ComputeNode {
    @Id
    @Column(name = "node_id", length = 64, nullable = false)
    private String nodeId;

    @Column(nullable = false, length = 255)
    private String hostname;

    @Column(name = "os_name", nullable = false, length = 128)
    private String osName;

    @Column(name = "agent_version", nullable = false, length = 32)
    private String agentVersion;

    @Column(name = "cpu_cores", nullable = false)
    private int cpuCores;

    @Column(name = "memory_bytes", nullable = false)
    private long memoryBytes;

    @Column(name = "gpu_name", nullable = false, length = 255)
    private String gpuName;

    @Column(name = "gpu_vram_bytes", nullable = false)
    private long gpuVramBytes;

    @Enumerated(EnumType.STRING)
    @Column(nullable = false, length = 16)
    private NodeStatus status;

    @Column(nullable = false)
    private boolean available;

    @Column(name = "registered_at", nullable = false)
    private Instant registeredAt;

    @Column(name = "last_heartbeat_at", nullable = false)
    private Instant lastHeartbeatAt;

    @Version
    private long version;

    protected ComputeNode() {
    }

    ComputeNode(String nodeId,
                String hostname,
                String osName,
                String agentVersion,
                int cpuCores,
                long memoryBytes,
                String gpuName,
                long gpuVramBytes,
                Instant now) {
        this.nodeId = nodeId;
        this.registeredAt = now;
        updateInventory(hostname, osName, agentVersion, cpuCores, memoryBytes,
                gpuName, gpuVramBytes);
        this.status = NodeStatus.ONLINE;
        this.available = true;
        this.lastHeartbeatAt = now;
    }

    void updateInventory(String hostname,
                         String osName,
                         String agentVersion,
                         int cpuCores,
                         long memoryBytes,
                         String gpuName,
                         long gpuVramBytes) {
        this.hostname = hostname;
        this.osName = osName;
        this.agentVersion = agentVersion;
        this.cpuCores = cpuCores;
        this.memoryBytes = memoryBytes;
        this.gpuName = gpuName;
        this.gpuVramBytes = gpuVramBytes;
    }

    void recordHeartbeat(boolean isAvailable, Instant now) {
        this.available = isAvailable;
        this.status = NodeStatus.ONLINE;
        this.lastHeartbeatAt = now;
    }

    void markOffline() {
        this.available = false;
        this.status = NodeStatus.OFFLINE;
    }

    public String getNodeId() {
        return nodeId;
    }

    public String getHostname() {
        return hostname;
    }

    public String getOsName() {
        return osName;
    }

    public String getAgentVersion() {
        return agentVersion;
    }

    public int getCpuCores() {
        return cpuCores;
    }

    public long getMemoryBytes() {
        return memoryBytes;
    }

    public String getGpuName() {
        return gpuName;
    }

    public long getGpuVramBytes() {
        return gpuVramBytes;
    }

    public NodeStatus getStatus() {
        return status;
    }

    public boolean isAvailable() {
        return available;
    }

    public Instant getRegisteredAt() {
        return registeredAt;
    }

    public Instant getLastHeartbeatAt() {
        return lastHeartbeatAt;
    }
}
