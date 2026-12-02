#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Anıl Alper Öner
# One-time setup for building YANKI (Linux x86-64):
#   1. fm1-base (the platform) in base/, at a tested commit, felucca-bsp in base/bsp, with the SMK-37 layer applied
#      (patches/: BOARD=smk37, the input HAL, LCD, pad LEDs and pad release, the flash map, the pitch wheel, the
#      installer; the same layer as the CHOPPAH SMK-37 Pro port's beta 1)
#   2. JieLi's Linux toolchain (clang for pi32v2) in ~/.jieli/toolchain
#   3. the three files of JieLi's AC79 SDK the package needs, in ~/fw-AC79_AIoT_SDK (checked by SHA-256)
# Re-running is safe: each step is skipped when it is already done.
set -e
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
FM1_BASE_URL="https://github.com/charlesvestal/fm1-base.git"
FM1_BASE_REF="c8e0599"                         # fm1-base, 2026-11; its felucca-bsp: 18eadad
BSP_REF="18eadad"
JIELI="${JIELI_HOME:-$HOME/.jieli}"
SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
SDK_TAG="AC79NN_SDK_V1.2.1_2023-12-13"
SDK_RAW="https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK/raw/$SDK_TAG/cpu/wl82/tools"

say() { printf '\n== %s\n' "$*"; }

say "1/3 fm1-base + the SMK-37 layer"
if [ ! -f base/.yanki-smk37 ]; then
    rm -rf base
    git clone -q "$FM1_BASE_URL" base
    git -C base checkout -q "$FM1_BASE_REF"
    git -C base submodule update -q --init bsp
    git -C base/bsp checkout -q "$BSP_REF"
    git -C base/bsp apply "$ROOT"/patches/felucca-bsp/*.patch
    for p in "$ROOT"/patches/fm1-base/*.patch; do   # (one at a time: 0003 only moves the bsp pointer, left out)
        git -C base apply --exclude=bsp "$p"
    done
    touch base/.yanki-smk37
fi
echo "base/ at $(git -C base rev-parse --short HEAD) + patches/"

say "2/3 JieLi toolchain"
if [ ! -d "$JIELI/toolchain" ]; then
    mkdir -p "$JIELI"
    curl -fL --retry 3 https://pkgman.jieliapp.com/s/linux-toolchain | tar -xJ -C "$JIELI"
    TC="$(ls -d "$JIELI"/jieli-linux-toolchains-* | sort | tail -1)"
    ln -sfn "$(basename "$TC")" "$JIELI/toolchain"
fi
echo "toolchain: $(readlink "$JIELI/toolchain" || echo "$JIELI/toolchain")"

say "3/3 AC79 SDK files"
mkdir -p "$SDK/cpu/wl82/tools/cfg"
check() { f="$SDK/cpu/wl82/tools/$1"; [ -f "$f" ] && [ "$(sha256sum "$f" | cut -d' ' -f1)" = "$2" ]; }
fetch() {   # gitee drops connections now and then: a few tries
    check "$1" "$2" && { echo "ok   $1"; return; }
    for i in 1 2 3 4 5 6 7 8 9 10; do
        curl -fsSL -o "$SDK/cpu/wl82/tools/$1" "$SDK_RAW/$1" && check "$1" "$2" && { echo "got  $1"; return; }
        sleep 3
    done
    echo "could not get $1 from gitee (try again, or clone the SDK at tag $SDK_TAG into $SDK)"; exit 1
}
fetch uboot.boot 4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4
fetch cfg_tool.bin 276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b
fetch cfg/eq_cfg_hw.bin 41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d
echo
echo "ready: ./build.sh  (and tests/run.sh)"
