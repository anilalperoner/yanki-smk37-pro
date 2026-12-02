#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# YANKI: the SMK-37 package (app/build/yanki-smk37.fwsc), or the host simulator with --host.
#   ./build.sh            the firmware, release VERSION (default below): app/build/yanki-smk37-VERSION.fwsc, identity
#                         SMK-37 Pro_9XY from VERSION X.Y (0.4: SMK-37 Pro_904; never _900, the dev builds')
#   ./build.sh --host     the simulator;  MODEL=elite|mke: other SMK models (untested)
set -e
cd "$(dirname "$0")"
[ -f base/.yanki-smk37 ] || { echo "first: scripts/bootstrap.sh"; exit 1; }
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}" AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
VERSION="${VERSION:-0.4}"
case " $* " in
    *" --host "*|*" --web "*) BOARD=smk37 exec python3 base/tools/build.py app "$@" ;;
    *) BOARD=smk37 exec python3 base/tools/build.py app --release "$VERSION" "$@" ;;
esac
