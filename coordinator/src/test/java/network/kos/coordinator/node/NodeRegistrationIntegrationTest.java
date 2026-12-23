package network.kos.coordinator.node;

import static org.assertj.core.api.Assertions.assertThat;
import static org.assertj.core.api.Assertions.assertThatThrownBy;

import io.grpc.ManagedChannel;
import io.grpc.ManagedChannelBuilder;
import java.time.Instant;
import java.util.List;
import network.kos.proto.HeartbeatRequest;
import network.kos.proto.NodeRegistryGrpc;
import network.kos.proto.RegisterNodeRequest;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;

@SpringBootTest(webEnvironment = SpringBootTest.WebEnvironment.NONE)
class NodeRegistrationIntegrationTest {
    @Autowired
    private GrpcServerRunner grpcServer;

    @Autowired
    private NodeRegistryService registry;

    @Autowired
    private NodeRepository repository;

    private ManagedChannel channel;

    @BeforeEach
    void clearNodes() {
        repository.deleteAll();
    }

    @AfterEach
    void closeChannel() {
        if (channel != null) {
            channel.shutdownNow();
        }
    }

    @Test
    void grpcRegistrationPersistsInventoryAndHeartbeatRefreshesStatus() {
        var client = client();
        var registered = client.registerNode(registration("node-001", "worker-a", 16));

        assertThat(registered.getNodeId()).isEqualTo("node-001");
        assertThat(registered.getStatus()).isEqualTo("ONLINE");
        assertThat(registered.getRegisteredAtEpochMillis()).isPositive();

        var stored = registry.getNode("node-001");
        assertThat(stored.hostname()).isEqualTo("worker-a");
        assertThat(stored.cpuCores()).isEqualTo(16);
        assertThat(stored.memoryBytes()).isPositive();
        assertThat(stored.status()).isEqualTo(NodeStatus.ONLINE);

        registry.markOfflineBefore(Instant.now().plusSeconds(1));
        assertThat(registry.getNode("node-001").status()).isEqualTo(NodeStatus.OFFLINE);

        var heartbeat = client.heartbeat(HeartbeatRequest.newBuilder()
                .setNodeId("node-001")
                .setSequence(1)
                .setAvailable(true)
                .build());
        assertThat(heartbeat.getStatus()).isEqualTo("ONLINE");
        assertThat(registry.getNode("node-001").available()).isTrue();
    }

    @Test
    void registrationRefreshesExistingNodeWithoutChangingOriginalRegistrationTime() {
        var client = client();
        client.registerNode(registration("node-002", "worker-old", 4));
        Instant originalRegistration = registry.getNode("node-002").registeredAt();

        client.registerNode(registration("node-002", "worker-new", 8));

        assertThat(repository.count()).isEqualTo(1);
        assertThat(registry.getNode("node-002").hostname()).isEqualTo("worker-new");
        assertThat(registry.getNode("node-002").cpuCores()).isEqualTo(8);
        assertThat(registry.getNode("node-002").registeredAt())
                .isEqualTo(originalRegistration);
    }

    @Test
    void rejectsMalformedNodeIdsAndUnknownHeartbeats() {
        var client = client();
        assertThatThrownBy(() -> client.registerNode(
                registration("../bad", "worker", 4)))
                .hasMessageContaining("node ID");
        assertThatThrownBy(() -> client.heartbeat(HeartbeatRequest.newBuilder()
                .setNodeId("not-registered")
                .setSequence(1)
                .setAvailable(true)
                .build()))
                .hasMessageContaining("node is not registered");
    }

    @Test
    void listNodesIsStableAndSorted() {
        var client = client();
        client.registerNode(registration("node-z", "worker-z", 4));
        client.registerNode(registration("node-a", "worker-a", 8));

        List<NodeView> nodes = registry.listNodes();

        assertThat(nodes).extracting(NodeView::nodeId)
                .containsExactly("node-a", "node-z");
    }

    private NodeRegistryGrpc.NodeRegistryBlockingStub client() {
        channel = ManagedChannelBuilder.forAddress("127.0.0.1", grpcServer.getPort())
                .usePlaintext()
                .build();
        return NodeRegistryGrpc.newBlockingStub(channel);
    }

    private static RegisterNodeRequest registration(
            String nodeId, String hostname, int cpuCores) {
        return RegisterNodeRequest.newBuilder()
                .setNodeId(nodeId)
                .setHostname(hostname)
                .setOsName("Linux test")
                .setAgentVersion("test")
                .setCpuCores(cpuCores)
                .setMemoryBytes(8L * 1024 * 1024 * 1024)
                .build();
    }
}
