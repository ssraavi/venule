#!/bin/sh
# Builds libwgpu_native.so into OUT, with only what Blood's window needs on
# Linux: Vulkan, and shaders in WGSL. packaging/linux/wgpu.sh runs it in
# Docker, and it runs as it is where Rust, Clang and git are installed.
# Usage: wgpu-build.sh OUT
#
# It is the code of wgpu-native v29.0.1.1, built for size: 2.9 MB in place of
# the release's 7.7 MB. It also reserves GPU memory in small blocks, as the
# README of Blood's ui package suggests, so that it takes 8 and 4 MiB at
# first in place of 128 and 64 MiB, however small the window.
set -eu
out=$(realpath "$1")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
git init -q
# v29.0.1.1
git fetch -q --depth 1 https://github.com/gfx-rs/wgpu-native \
    6aed50955d934ac36049ba8d002034841633ae02
git checkout -q FETCH_HEAD
git submodule -q update --init --depth 1
hints='memory_hints: Default::default(),'
if [ "$(grep -c "$hints" src/conv.rs)" != 1 ]; then
    echo "src/conv.rs has changed: look again at the memory hints." >&2
    exit 1
fi
sed -i "s/$hints/memory_hints: wgt::MemoryHints::MemoryUsage,/" src/conv.rs
CARGO_PROFILE_RELEASE_OPT_LEVEL=z CARGO_PROFILE_RELEASE_LTO=fat \
CARGO_PROFILE_RELEASE_CODEGEN_UNITS=1 CARGO_PROFILE_RELEASE_PANIC=abort \
CARGO_PROFILE_RELEASE_STRIP=symbols \
    cargo build -q --release --locked --no-default-features \
    --features vulkan,wgsl
cp target/release/libwgpu_native.so "$out/"
