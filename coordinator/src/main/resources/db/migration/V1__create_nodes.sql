CREATE TABLE kos_nodes (
    node_id VARCHAR(64) PRIMARY KEY,
    hostname VARCHAR(255) NOT NULL,
    os_name VARCHAR(128) NOT NULL,
    agent_version VARCHAR(32) NOT NULL,
    cpu_cores INTEGER NOT NULL CHECK (cpu_cores BETWEEN 1 AND 4096),
    memory_bytes BIGINT NOT NULL CHECK (memory_bytes > 0),
    gpu_name VARCHAR(255) NOT NULL DEFAULT '',
    gpu_vram_bytes BIGINT NOT NULL DEFAULT 0 CHECK (gpu_vram_bytes >= 0),
    status VARCHAR(16) NOT NULL CHECK (status IN ('ONLINE', 'OFFLINE')),
    available BOOLEAN NOT NULL,
    registered_at TIMESTAMPTZ NOT NULL,
    last_heartbeat_at TIMESTAMPTZ NOT NULL,
    version BIGINT NOT NULL DEFAULT 0
);

CREATE INDEX idx_kos_nodes_status_available
    ON kos_nodes (status, available);

CREATE INDEX idx_kos_nodes_last_heartbeat
    ON kos_nodes (last_heartbeat_at);
