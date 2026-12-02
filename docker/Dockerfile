# Reproducible build/test environment for Zion-RPU (host tests + Cortex-R5F cross checks).
# The AMD BSP/Vitis toolchain used for the real firmware image is NOT in this image (it is licensed
# and large): mount it and pass BSP_DIR/GLUE_DIR to `make r5` (see doc/bringup-kv260.md).
FROM ubuntu:24.04

ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build git ca-certificates \
        gcc-arm-none-eabi libnewlib-arm-none-eabi binutils-arm-none-eabi \
        clang-format cppcheck gcovr lcov python3 curl \
    && apt-get clean

WORKDIR /workspace
