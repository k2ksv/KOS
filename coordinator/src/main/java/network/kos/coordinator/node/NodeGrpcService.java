package network.kos.coordinator.node;

import io.grpc.Status;
import io.grpc.stub.StreamObserver;
import network.kos.proto.HeartbeatRequest;
import network.kos.proto.HeartbeatResponse;
import network.kos.proto.NodeRegistryGrpc;
import network.kos.proto.RegisterNodeRequest;
import network.kos.proto.RegisterNodeResponse;
import org.springframework.stereotype.Component;

@Component
public class NodeGrpcService extends NodeRegistryGrpc.NodeRegistryImplBase {
    private final NodeRegistryService registry;

    public NodeGrpcService(NodeRegistryService registry) {
        this.registry = registry;
    }

    @Override
    public void registerNode(RegisterNodeRequest request,
                             StreamObserver<RegisterNodeResponse> observer) {
        try {
            ComputeNode node = registry.register(request);
            observer.onNext(RegisterNodeResponse.newBuilder()
                    .setNodeId(node.getNodeId())
                    .setStatus(node.getStatus().name())
                    .setRegisteredAtEpochMillis(node.getRegisteredAt().toEpochMilli())
                    .build());
            observer.onCompleted();
        } catch (IllegalArgumentException exception) {
            observer.onError(Status.INVALID_ARGUMENT
                    .withDescription(exception.getMessage())
                    .asRuntimeException());
        } catch (RuntimeException exception) {
            observer.onError(Status.INTERNAL
                    .withDescription("node registration could not be persisted")
                    .withCause(exception)
                    .asRuntimeException());
        }
    }

    @Override
    public void heartbeat(HeartbeatRequest request,
                          StreamObserver<HeartbeatResponse> observer) {
        try {
            ComputeNode node = registry.heartbeat(request);
            observer.onNext(HeartbeatResponse.newBuilder()
                    .setNodeId(node.getNodeId())
                    .setStatus(node.getStatus().name())
                    .setLastHeartbeatEpochMillis(node.getLastHeartbeatAt().toEpochMilli())
                    .build());
            observer.onCompleted();
        } catch (NodeNotFoundException exception) {
            observer.onError(Status.NOT_FOUND
                    .withDescription(exception.getMessage())
                    .asRuntimeException());
        } catch (IllegalArgumentException exception) {
            observer.onError(Status.INVALID_ARGUMENT
                    .withDescription(exception.getMessage())
                    .asRuntimeException());
        } catch (RuntimeException exception) {
            observer.onError(Status.INTERNAL
                    .withDescription("node heartbeat could not be persisted")
                    .withCause(exception)
                    .asRuntimeException());
        }
    }
}
