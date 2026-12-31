#!/bin/sh
# Builds Venule for a release, as small as it gets, to OUT (build/venule if
# none is given). Usage: packaging/build.sh [OUT]
#
# It leaves out the source lines that a crash would name. With LLVM's linker
# beside the clang in BLOOD_CC (ld.lld, or ld64.lld on a Mac), it also builds
# the C code for size, optimizes the whole program at once and merges equal
# functions, through packaging/clang-small. Without that linker it builds as
# before. Nothing is left out of the app either way.
set -eu
cd "$(dirname "$0")/.."
out=${1:-build/venule}
cc=$(command -v "${BLOOD_CC:-clang}")
real=$(readlink -f "$cc" 2>/dev/null || echo "$cc")
dir=$(dirname "$real")
lto=off
mkdir -p build "$(dirname "$out")"
if [ -x "$dir/ld.lld" ] || [ -x "$dir/ld64.lld" ]; then
    cp packaging/clang-small build/clang-small
    chmod +x build/clang-small
    VENULE_CLANG=$real
    BLOOD_CC=$PWD/build/clang-small
    export VENULE_CLANG BLOOD_CC
    lto=full
fi
blood build venule.app.main --opt z --lto "$lto" --strip-blame -o "$out"
