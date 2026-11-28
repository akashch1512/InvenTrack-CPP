# =============================================================================
# StoreForge / InvenTrack - Live Browser Demo Dockerfile (ttyd + SQLite)
# =============================================================================

# Stage 1: Build storeforge_cli with SQLite3 (no Postgres)
FROM ubuntu:22.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    libsqlite3-dev \
    curl \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY CMakeLists.txt ./
COPY include ./include
COPY src ./src
COPY sql ./sql

RUN cmake -B build -S . \
    -DCMAKE_BUILD_TYPE=Release \
    -DSTOREFORGE_BUILD_TESTS=OFF \
    -DSTOREFORGE_ENABLE_POSTGRES=OFF \
    -DSTOREFORGE_ENABLE_SQLITE=ON \
    && cmake --build build --config Release -j"$(nproc)"

ARG TTYD_VERSION=1.7.7
RUN ARCH="$(dpkg --print-architecture)" && \
    case "$ARCH" in \
        amd64) TTYD_ARCH="x86_64" ;; \
        arm64) TTYD_ARCH="aarch64" ;; \
        *) echo "Unsupported architecture: $ARCH" >&2; exit 1 ;; \
    esac && \
    curl -fsSL "https://github.com/tsl0922/ttyd/releases/download/${TTYD_VERSION}/ttyd.${TTYD_ARCH}" \
        -o /usr/local/bin/ttyd && \
    chmod +x /usr/local/bin/ttyd

# Stage 2: Minimal Runtime Image
FROM ubuntu:22.04 AS runtime

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    libsqlite3-0 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

RUN groupadd -r storeforge && useradd -r -g storeforge storeforge

WORKDIR /app

COPY --from=builder /app/build/storeforge_cli /usr/local/bin/storeforge_cli
COPY --from=builder /usr/local/bin/ttyd /usr/local/bin/ttyd
COPY demo/session.sh /app/session.sh
COPY demo/web/index.html /app/web/index.html

RUN chmod +x /app/session.sh && chown -R storeforge:storeforge /app

USER storeforge

EXPOSE 7681

CMD ["ttyd", "-W", "-p", "7681", "-m", "20", "-P", "30", "-O", "-I", "/app/web/index.html", "/app/session.sh"]
