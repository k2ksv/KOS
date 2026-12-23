package network.kos.coordinator.node;

import io.grpc.Server;
import io.grpc.netty.shaded.io.grpc.netty.NettyServerBuilder;
import java.io.IOException;
import java.net.InetSocketAddress;
import org.springframework.beans.factory.DisposableBean;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.boot.ApplicationArguments;
import org.springframework.boot.ApplicationRunner;
import org.springframework.stereotype.Component;

@Component
public class GrpcServerRunner implements ApplicationRunner, DisposableBean {
    private final int port;
    private final String host;
    private final NodeGrpcService nodeGrpcService;
    private Server server;

    public GrpcServerRunner(
            @Value("${kos.grpc.host:127.0.0.1}") String host,
            @Value("${kos.grpc.port:9090}") int port,
            NodeGrpcService nodeGrpcService) {
        this.host = host;
        this.port = port;
        this.nodeGrpcService = nodeGrpcService;
    }

    @Override
    public void run(ApplicationArguments arguments) throws IOException {
        server = NettyServerBuilder.forAddress(new InetSocketAddress(host, port))
                .addService(nodeGrpcService)
                .build()
                .start();
    }

    public int getPort() {
        if (server == null) {
            throw new IllegalStateException("gRPC server has not started");
        }
        return server.getPort();
    }

    @Override
    public void destroy() throws InterruptedException {
        if (server != null) {
            server.shutdown();
            if (!server.awaitTermination(5, java.util.concurrent.TimeUnit.SECONDS)) {
                server.shutdownNow();
                server.awaitTermination();
            }
        }
    }
}
