package network.kos.coordinator.node;

import java.time.Duration;
import java.time.Instant;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.scheduling.annotation.Scheduled;
import org.springframework.stereotype.Component;

@Component
public class NodeHeartbeatMonitor {
    private final NodeRegistryService registry;
    private final Duration timeout;

    public NodeHeartbeatMonitor(
            NodeRegistryService registry,
            @Value("${kos.node.heartbeat-timeout:30s}") Duration timeout) {
        this.registry = registry;
        this.timeout = timeout;
    }

    @Scheduled(fixedDelayString = "${kos.node.sweep-interval:10000}")
    public void markExpiredNodesOffline() {
        registry.markOfflineBefore(Instant.now().minus(timeout));
    }
}
