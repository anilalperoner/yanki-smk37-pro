#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# YANKI's tests (after scripts/bootstrap.sh):
#   the engine's demos rendered to WAV, no NaN, a level in bounds          build/wav/*.wav
#   the controls on the simulated SMK-37                                     tests/scenarios/smk37.txt
#   the SMK-37 layer's flash tests on YANKI's package:
#     smk37_flash_test   the protected ranges (0x0-0x3FFF, 0xC0000-0xC1FFF BTIF + calibration, 0xF4000-, 0xFF000-)
#                        refused by every write path; the store and staging windows
#     smk37_ota_test     the update entry: staging at 0xBB000, an FM-1 package refused (STOCK: M-VAVE's V016 taken)
#     smk37_ldr_test     the update loader on a real unit's flash (DUMP): the app area written, the rest byte for byte
#     smk37_install_test the installer: the model checked on every path
# DUMP (a 1 MiB flash backup) and STOCK (M-VAVE's SMK-37 Pro_016.fwsc) are optional, the user's own, never committed.
#   DUMP=... STOCK=... FM1=an-FM-1-package.fwsc tests/run.sh
set -eu
cd "$(dirname "$0")/.."
OUT=build/tests
mkdir -p "$OUT" build/wav build/sim
FAIL=0
run() { n="$1"; shift; if "$@" > "$OUT/$n.log" 2>&1; then echo "  ok   $n"; else echo "  FAIL $n"; tail -20 "$OUT/$n.log"; FAIL=1; fi; }
run engine sh -c "cc -O2 -Wall -Wextra -Werror -Iapp/dsp -Ibase/include tests/render.c app/dsp/yk.c -o $OUT/render -lm && $OUT/render build/wav"
mkdir -p build/fxwav
run effects sh -c "cc -O2 -Wall -Wextra -Werror -Iapp/dsp -Ibase/include tests/render_fx.c app/dsp/yk.c app/dsp/fx.c -o $OUT/render_fx -lm && $OUT/render_fx build/fxwav"
./build.sh > "$OUT/build.log" 2>&1 || { echo "  FAIL build"; tail -20 "$OUT/build.log"; exit 1; }
cp app/build/yanki-smk37-"${VERSION:-0.4}".fwsc "$OUT/yanki-smk37.fwsc"
./build.sh --host > "$OUT/build-host.log" 2>&1 || { echo "  FAIL build --host"; exit 1; }
app/build/host/yanki-smk37_host tests/scenarios/smk37.txt build/sim > "$OUT/controls.log" 2>&1 || true
if grep -q "EXPECTATIONS FAILED\|^FAIL" "$OUT/controls.log"; then echo "  FAIL controls"; grep FAIL "$OUT/controls.log"; FAIL=1; else echo "  ok   controls (simulator)"; fi
B=base
F="-std=c11 -O1 -w -DBOARD_SMK37=1 -I$B/bsp/chip -I$B/bsp/boards/smk37"
P="$OUT/yanki-smk37.fwsc"
run flash-map sh -c "cc $F -o $OUT/flash $B/tests/smk37_flash_test.c && $OUT/flash ${DUMP:-}"
if [ -n "${FM1:-}" ]; then
    run ota sh -c "cc $F -o $OUT/ota $B/tests/smk37_ota_test.c && $OUT/ota $P $FM1 ${STOCK:+\"$STOCK\"}"
    run install python3 $B/tests/smk37_install_test.py "$P" "$FM1" ${STOCK:+"$STOCK"}
else
    echo "  --   ota, install: give FM1=an-FM-1-package.fwsc (to check it is refused)"
fi
run loader sh -c "cc $F -o $OUT/ldr $B/tests/smk37_ldr_test.c && $OUT/ldr $P ${DUMP:-}"
[ "$FAIL" = 0 ] && echo "yanki: all passed" || { echo "yanki: FAILED"; exit 1; }
