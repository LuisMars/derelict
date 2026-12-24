#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# What the build needs from others, into third_party/: tools/fetch.sh [sdl] [fonts] [web]. Without arguments: sdl.
# sdl is for PC and web, web adds Emscripten, fonts are needed only to draw the letters or the logo again.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p third_party/fonts

get() {     # url sha256 file
    [[ -f $3 ]] && echo "$2  $3" | sha256sum -c --quiet && return
    curl -fL --retry 2 -o "$3.part" "$1"
    echo "$2  $3.part" | sha256sum -c --quiet || { echo "$1 is not the file this project was made with" >&2; exit 1; }
    mv "$3.part" "$3"
}

for what in "${@:-sdl}"; do
    case $what in
    sdl)
        [[ -d third_party/SDL3-3.4.22 ]] && continue
        get https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz \
            60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427 third_party/SDL3-3.4.22.tar.gz
        tar -xzf third_party/SDL3-3.4.22.tar.gz -C third_party ;;
    fonts)
        g=https://raw.githubusercontent.com/google/fonts/main/ofl
        get $g/anton/Anton-Regular.ttf a4ba3a92350ebb031da0cb47630ac49eb265082ca1bc0450442f4a83ab947cab third_party/fonts/Anton-Regular.ttf
        get $g/rajdhani/Rajdhani-Bold.ttf 691470dd3286a14e9677940d0bf75796179841ba5215cbda1a2c8910a3226afd third_party/fonts/Rajdhani-Bold.ttf
        get $g/sairastencilone/SairaStencilOne-Regular.ttf 781496fdaf8e04cf6741b31025f6b4ba84f66021b097a8e0d85cbea2180cf223 third_party/fonts/SairaStencilOne-Regular.ttf ;;
    web)
        [[ -d third_party/emsdk ]] || git clone --depth 1 https://github.com/emscripten-core/emsdk.git third_party/emsdk
        third_party/emsdk/emsdk install 7.0.5
        third_party/emsdk/emsdk activate 7.0.5 ;;
    *) echo "usage: $0 [sdl] [fonts] [web]" >&2; exit 2 ;;
    esac
done
