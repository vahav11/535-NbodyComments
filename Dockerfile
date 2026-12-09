FROM ubuntu:24.04 AS builder

RUN apt-get update && apt-get install -y \
    build-essential \
    openmpi-bin \
    libopenmpi-dev \
    xorg-dev \
    cmake \
    git \
    libgl1-mesa-dev \
    libx11-dev \
    libxrandr-dev \
    libxinerama-dev \
    libxcursor-dev \
    libxi-dev \
    python3 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY ./src /app/src/
COPY ./include /app/include/
COPY CMakeLists.txt /app/
RUN mkdir -p build && cd build && cmake .. && cmake --build .

# --- Stage 2: Runtime ---
FROM ubuntu:24.04

RUN apt-get update && apt-get install -y --no-install-recommends \
    openmpi-bin \
    openssh-client \
    openssh-server \
    libgomp1 \
    && rm -rf /var/lib/apt/lists/* \
    && mkdir -p /run/sshd /app

RUN groupadd --gid 1001 mpi \
    && useradd --create-home --uid 1001 --gid mpi --shell /bin/bash mpi \
    && usermod -p '*' mpi


RUN ssh-keygen -t ed25519 -f /etc/ssh/ssh_host_ed25519_key_mpi -N "" \
    && chown mpi:mpi /etc/ssh/ssh_host_ed25519_key_mpi* \
    && echo "HostKey /etc/ssh/ssh_host_ed25519_key_mpi" >> /etc/ssh/sshd_config \
    && echo "PidFile /tmp/sshd.pid" >> /etc/ssh/sshd_config \
    && echo "StrictModes no" >> /etc/ssh/sshd_config


WORKDIR /app
COPY --from=builder /app/build/N-body /app/N-body
RUN chown -R mpi:mpi /app
