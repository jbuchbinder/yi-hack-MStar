FROM debian:bookworm
ENV DEBIAN_FRONTEND=noninteractive
# Cross C compiler for the aws-lc-sys C/asm code (binutils 2.40), plus a host
# C compiler for Rust build scripts/proc-macros. Rust itself is supplied from
# the host toolchain mounted at /mnt/rustup and links the musl static binary
# with its bundled rust-lld.
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
    build-essential gcc-arm-linux-gnueabihf binutils-arm-linux-gnueabihf libc6-dev-armhf-cross linux-libc-dev-armhf-cross ca-certificates >/dev/null 2>&1 \
    && rm -rf /var/lib/apt/lists/*
