package network.kos.coordinator.node;

import java.util.List;
import org.springframework.http.HttpStatus;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;
import org.springframework.web.server.ResponseStatusException;

@RestController
@RequestMapping("/api/v1/nodes")
public class NodeController {
    private final NodeRegistryService registry;

    public NodeController(NodeRegistryService registry) {
        this.registry = registry;
    }

    @GetMapping
    public List<NodeView> listNodes() {
        return registry.listNodes();
    }

    @GetMapping("/{nodeId}")
    public NodeView getNode(@PathVariable String nodeId) {
        try {
            return registry.getNode(nodeId);
        } catch (NodeNotFoundException exception) {
            throw new ResponseStatusException(HttpStatus.NOT_FOUND, exception.getMessage());
        }
    }
}
