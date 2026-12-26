# Context: out/elemental-moba-<version>-linux from install/linux/make_packages.sh.
FROM ubuntu:24.04

# The staged executables find SDL3, SDL3_ttf, ENet and optional ONNX via RPATH.
# SDL also loads the active display, graphics and audio backends dynamically.
RUN apt-get update && apt-get install -y --no-install-recommends \
    diffutils libdbus-1-3 libdecor-0-plugin-1-cairo libdrm2 libegl1 libgbm1 \
    libgl1 libgl1-mesa-dri libgles2 libpulse0 libudev1 liburing2 libvulkan1 libstdc++6 \
    libwayland-client0 libwayland-cursor0 libwayland-egl1 libx11-6 libxcursor1 \
    libxext6 libxfixes3 libxi6 libxkbcommon0 libxrandr2 libxss1 libxtst6 \
    mesa-vulkan-drivers && apt-get clean && \
    install -d -o 1000 -g 1000 -m 0700 /data

WORKDIR /opt/elemental-moba
COPY . ./
# The read-only install activates install/launcher.sh's per-version data copy.
ENV HOME=/data XDG_DATA_HOME=/data
USER 1000:1000
EXPOSE 7777/udp 7778/udp
ENTRYPOINT ["/opt/elemental-moba/elemental-moba"]
