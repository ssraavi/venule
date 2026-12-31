#!/bin/sh
# Builds the small libwgpu_native.so into FOLDER in Docker, with a fixed
# Rust, so that every build is the same. See wgpu-build.sh.
# Usage: packaging/linux/wgpu.sh FOLDER
set -eu
mkdir -p "$1"
here=$(cd "$(dirname "$0")" && pwd)
docker run --rm -v "$(realpath "$1"):/out" -v "$here:/build:ro" \
    rust:1.93-bookworm@sha256:7c4ae649a84014c467d79319bbf17ce2632ae8b8be123ac2fb2ea5be46823f31 \
    sh -ec '
        apt-get update -q > /dev/null
        apt-get install -yq --no-install-recommends libclang-dev clang \
            > /dev/null
        sh /build/wgpu-build.sh /out
    '
