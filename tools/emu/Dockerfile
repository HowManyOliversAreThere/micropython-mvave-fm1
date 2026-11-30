# Runs fm1-emu (ref/fm1-emu) headless: Rust plus the audio/window libraries
# that fm1-live links against (it opens no window under --shot).
FROM rust:1-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
        pkg-config libasound2-dev libx11-dev libxcursor-dev libxrandr-dev \
        libxi-dev libxkbcommon-dev libwayland-dev \
    && rm -rf /var/lib/apt/lists/*
