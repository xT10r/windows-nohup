# syntax=docker/dockerfile:1.7
# ------------------------------------------------------------------------
# winnohup-builder — сборка winnohup.exe для Windows (windows/amd64)
# Среда: Debian + mingw-w64 (x86_64-w64-mingw32-gcc)
# ------------------------------------------------------------------------

FROM debian:trixie-slim AS builder

ENV DEBIAN_FRONTEND=noninteractive \
    MINGW_TRIPLET=x86_64-w64-mingw32 \
    CC=x86_64-w64-mingw32-gcc \
    WORKDIR=/workspace

WORKDIR ${WORKDIR}

RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates \
    make \
    mingw-w64 \
    gcc-mingw-w64-x86-64 \
    zip \
    && apt-get clean \
    && rm -rf /var/lib/apt/lists/* /tmp/* /var/tmp/* \
    && ${CC} --version && ${MINGW_TRIPLET}-windres --version