# Build environment for the FM-1 MicroPython port. The JieLi toolchain is
# mounted at /jieli at run time (see tools/jl, tools/dmake).
FROM --platform=linux/amd64 debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends make python3 git ca-certificates && rm -rf /var/lib/apt/lists/*
