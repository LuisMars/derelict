#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# ./build.sh pc | web | test | run [args]
set -euo pipefail
cd "$(dirname "$0")"
root=$PWD
jobs=${JOBS:-6}
for tool in cmake ninja; do
    if ! command -v "$tool" >/dev/null; then
        for exe in "$HOME"/.espressif/tools/"$tool"/*/{bin/,}"$tool"; do
            if [[ -x "$exe" ]]; then export PATH="$(dirname "$exe"):$PATH"; break; fi
        done
    fi
done

# STUB_DRAW=1 builds with test/stub_draw.c in place of the renderer.
stub=-DSTUB_DRAW=$([[ ${STUB_DRAW:-0} == 1 ]] && echo ON || echo OFF)

pc() {
    local flags=("$stub")
    # Headers unpacked from Debian packages, for machines without the -dev packages.
    local sys=$root/third_party/sysroot/usr
    if [[ -d $sys/include ]]; then
        flags+=("-DCMAKE_INCLUDE_PATH=$sys/include" "-DCMAKE_LIBRARY_PATH=$sys/lib/x86_64-linux-gnu"
                "-DCMAKE_C_FLAGS=-idirafter $sys/include")
        export PKG_CONFIG_PATH=$sys/lib/x86_64-linux-gnu/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}
    fi
    # SDL refuses to configure X11 without these unless told to go without.
    cmake -G Ninja -S . -B build-pc "${flags[@]}" -DSDL_X11_XTEST=OFF
    cmake --build build-pc --parallel "$jobs"
}

web() {
    EMSDK_QUIET=1 source third_party/emsdk/emsdk_env.sh
    emcmake cmake -G Ninja -S . -B build-web "$stub"
    cmake --build build-web --parallel "$jobs" --target derelict
    cp sdl/web/* build-web/www/
    for f in index.wasm index.js index.html; do gzip -9 -k -f -n "build-web/www/$f"; done      # for servers that send these
    echo "web build in build-web/www/"
}

case ${1:-pc} in
    pc) pc ;;
    web) web ;;
    test) pc; ctest --test-dir build-pc --output-on-failure ;;
    run) shift; pc; exec build-pc/derelict "$@" ;;
    *) echo "usage: $0 pc|web|test|run [args]" >&2; exit 2 ;;
esac
