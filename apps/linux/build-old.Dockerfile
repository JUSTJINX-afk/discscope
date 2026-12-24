# The Linux version is built on Ubuntu 20.04 on purpose: programs built there also run on every newer system.
FROM ubuntu:20.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update -q && apt-get install -y -q --no-install-recommends g++ ninja-build pkg-config python3-pip ca-certificates libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev libxfixes-dev libwayland-dev libxkbcommon-dev wayland-protocols libegl-dev libgl-dev libdbus-1-dev && pip3 install -q cmake==3.31.6
