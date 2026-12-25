#!/bin/bash
# The SX200 IS film OS (chdk/filmos) against a pretend camera, under the address and undefined-behaviour sanitizers.
#   CHDK_SRC=... run_filmos_sx200.sh BUILD_DIR PHOTO.DNG WORK_DIR
# BUILD_DIR is what chdk/build_filmos_sx200.sh made, with MF_CARD_DIR. PHOTO.DNG: one written by CHDK.
set -euo pipefail
R="$(cd "$(dirname "$0")/.." && pwd)"
B="$(cd "$1" && pwd)"; DNG="$(realpath "$2")"; mkdir -p "$3"; W="$(cd "$3" && pwd)"
F="$B/eos/ml-dev/filmos"; D="$R/chdk/filmos"; M="$R/ml/filmos"
rm -rf "$W/o"; mkdir -p "$W/o"; cd "$W/o"
CC="${CC:-gcc}"
X="-std=gnu11 -g -O1 -fsanitize=address,undefined -fno-sanitize=alignment -Wno-unused-parameter"
DF='-DFOS_POWERSHOT -DFOS_LOWMEM -DFOS_ROW_PAIRS -DFOS_CR3 -DMF_SX200 -DMF_NO_COUNTER -DMF_ROLLS_IN_MFILM -DMF_CAMERA_KIND=CAMERA_PALETTE -DMF_RAW_EXT=".DNG"'
I="-I$M/shim -I$R/src -I$R/chdk/core -I$F -I$M -I$D"
pids=(); c() { "$CC" $X "$@" & pids+=($!); }
for f in "$M"/sx_core.c "$M"/fos_cr3.c "$D"/cf_screen.c "$R"/chdk/core/mf_{port,rolls}.c "$R"/src/mfilm_{fmt,cr2,mem,roll}.c; do c -Wall $DF $I -c "$f"; done
for s in gfx film ui shelf spr pages hud print dark dev lab looks jpeg lang font; do c -w $DF -Dsnprintf=mf_snprintf -I"$F" -I"$R/chdk/core" -I"$M" -c "$F/fos_$s.c"; done
for s in eos_pages eos_dark touch tfont dial lite lens; do c -w $DF -Dsnprintf=mf_snprintf -I"$F" -I"$R/chdk/core" -c "$R/chdk/core/fos_$s.c"; done
mkdir -p inc; cp "$CHDK_SRC/include/semaphore.h" inc/
c -w -Iinc -c "$CHDK_SRC/core/suba.c"
c -Wall -Wextra -Wno-unused-parameter -c "$R/tests/filmos_sx200_sim.c"
for p in "${pids[@]}"; do wait "$p"; done
"$CC" $X *.o -lpthread -lm -o "$W/sim"
head -c 5000000 "$DNG" > "$W/cut.DNG"
export ASAN_OPTIONS=detect_leaks=0
export SIM_HEAP_KB="${SIM_HEAP_KB:-$(cat "$B/heap_kb.txt")}"

LOAD="W0 4000 S 2000 S 3500 h +2"; LOAD="${LOAD#W0 }"
run() {   # name, picture, script, what must be on the card
    local d="$W/$1"; rm -rf "$d"; mkdir -p "$d/shots" "$d/card/DCIM/100CANON"
    cp -r "$B/MFILM" "$d/card/"
    if SIM_DNG="$2" "$W/sim" "$d/card" "$d/shots" "$3" > "$d/out.txt" 2>&1 && (cd "$d/card/MFILM" && eval "$4"); then echo "ok    $1: $(tail -1 "$d/out.txt")"
    else echo "FAIL  $1"; grep -vE '^ +#[0-9]+[0-9]' "$d/out.txt" | tail -12; return 1; fi
}
two='[ $(ls PRINTS/*/*.JPG | wc -l) = 2 ]'
pids=()
run shelf    "$DNG"       "4000 !1 S 2000 !2 R R 2000 !3 x 700 !4 I D 2000 !5 P 3000 !6" "true" & pids+=($!)
run roll     "$DNG"       "$LOAD +3 O 3000 !0 S 2000 !1 S 3000 !2 D S 1500 !d1 2500 !d2 3000 !d3 18000 !3 S 3000 !4 S 3000 !5" "$two" & pids+=($!)
run cut      "$W/cut.DNG" "$LOAD O 3000 S 2000 S 3000 S 9000 !1" '! ls PRINTS/*/*.JPG 2>/dev/null' & pids+=($!)
run stopped  "$DNG"       "$LOAD +3 O 3000 S 2000 S 3000 S 900 h O 3000 !1" "true" & pids+=($!)
run shelves  "$DNG"       "4000 S 2000 D 2500 !1 R R 2500 !2 D 2500 !3 D 2500 !4 U U U 2500 !5" "true" & pids+=($!)
run settings "$DNG"       "4000 I 2000 !1 D 800 R 2500 M 1000 !2" '[ -s SET_A.BIN ] || [ -s SET_B.BIN ]' & pids+=($!)
bad=0; for p in "${pids[@]}"; do wait "$p" || bad=1; done
exit $bad
