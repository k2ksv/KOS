package network.kos.coordinator.node;

public class NodeNotFoundException extends RuntimeException {
    public NodeNotFoundException(String nodeId) {
        super("node is not registered: " + nodeId);
    }
}
