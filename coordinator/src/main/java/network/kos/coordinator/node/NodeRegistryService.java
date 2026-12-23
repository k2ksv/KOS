package network.kos.coordinator.node;

import java.time.Instant;
import java.util.List;
import java.util.regex.Pattern;
import network.kos.proto.HeartbeatRequest;
import network.kos.proto.RegisterNodeRequest;
import org.springframework.data.domain.Sort;
import org.springframework.stereotype.Service;
import org.springframework.transaction.annotation.Transactional;

@Service
public class NodeRegistryService {
    private static final Pattern NODE_ID =
            Pattern.compile("[A-Za-z0-9][A-Za-z0-9._-]{0,63}");
    private static final int MAX_CPU_CORES = 4096;

    private final NodeRepository repository;

    public NodeRegistryService(NodeRepository repository) {
        this.repository = repository;
    }

    @Transactional
    public ComputeNode register(RegisterNodeRequest request) {
        validateRegistration(request);
        Instant now = Instant.now();
        ComputeNode node = repository.findById(request.getNodeId())
                .orElseGet(() -> new ComputeNode(
                        request.getNodeId(),
                        request.getHostname(),
                        request.getOsName(),
                        request.getAgentVersion(),
                        request.getCpuCores(),
                        request.getMemoryBytes(),
                        request.getGpuName(),
                        request.getGpuVramBytes(),
                        now));
        node.updateInventory(
                request.getHostname(),
                request.getOsName(),
                request.getAgentVersion(),
                request.getCpuCores(),
                request.getMemoryBytes(),
                request.getGpuName(),
                request.getGpuVramBytes());
        node.recordHeartbeat(true, now);
        return repository.saveAndFlush(node);
    }

    @Transactional
    public ComputeNode heartbeat(HeartbeatRequest request) {
        if (!isValidNodeId(request.getNodeId()) || request.getSequence() == 0) {
            throw new IllegalArgumentException("heartbeat identity or sequence is invalid");
        }
        ComputeNode node = repository.findById(request.getNodeId())
                .orElseThrow(() -> new NodeNotFoundException(request.getNodeId()));
        node.recordHeartbeat(request.getAvailable(), Instant.now());
        return repository.saveAndFlush(node);
    }

    @Transactional(readOnly = true)
    public List<NodeView> listNodes() {
        return repository.findAll(Sort.by("nodeId")).stream()
                .map(NodeView::from)
                .toList();
    }

    @Transactional(readOnly = true)
    public NodeView getNode(String nodeId) {
        return repository.findById(nodeId)
                .map(NodeView::from)
                .orElseThrow(() -> new NodeNotFoundException(nodeId));
    }

    @Transactional
    public int markOfflineBefore(Instant cutoff) {
        return repository.markOfflineBefore(cutoff);
    }

    private static void validateRegistration(RegisterNodeRequest request) {
        if (!isValidNodeId(request.getNodeId())) {
            throw new IllegalArgumentException("node ID must contain 1-64 safe characters");
        }
        if (request.getHostname().isBlank() || request.getHostname().length() > 255 ||
                request.getOsName().isBlank() || request.getOsName().length() > 128 ||
                request.getAgentVersion().isBlank() || request.getAgentVersion().length() > 32) {
            throw new IllegalArgumentException("node identity metadata is invalid");
        }
        if (request.getCpuCores() == 0 || request.getCpuCores() > MAX_CPU_CORES ||
                request.getMemoryBytes() <= 0 ||
                request.getGpuVramBytes() < 0 ||
                request.getGpuName().length() > 255) {
            throw new IllegalArgumentException("node resource inventory is invalid");
        }
        if (request.getGpuName().isBlank() && request.getGpuVramBytes() != 0) {
            throw new IllegalArgumentException("GPU memory requires a GPU name");
        }
    }

    private static boolean isValidNodeId(String nodeId) {
        return NODE_ID.matcher(nodeId).matches();
    }
}
