package network.kos.coordinator.node;

import java.time.Instant;
import org.springframework.data.jpa.repository.JpaRepository;
import org.springframework.data.jpa.repository.Modifying;
import org.springframework.data.jpa.repository.Query;
import org.springframework.data.repository.query.Param;

public interface NodeRepository extends JpaRepository<ComputeNode, String> {
    @Modifying(clearAutomatically = true, flushAutomatically = true)
    @Query("""
            update ComputeNode node
            set node.status = network.kos.coordinator.node.NodeStatus.OFFLINE,
                node.available = false,
                node.version = node.version + 1
            where node.status = network.kos.coordinator.node.NodeStatus.ONLINE
              and node.lastHeartbeatAt < :cutoff
            """)
    int markOfflineBefore(@Param("cutoff") Instant cutoff);
}
