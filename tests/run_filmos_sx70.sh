#!/bin/bash
# The SX70 HS film OS (ml/filmos) against a pretend camera, under the address and undefined-behaviour sanitizers.
#   run_filmos_sx70.sh BUILD_DIR RAW.CR3 CRAW.CR3 WORK_DIR
# BUILD_DIR is what ml/build_filmos_sx70.sh made, with MF_CARD_DIR. Screens are left in WORK_DIR/NAME/shots.
set -euo pipefail
R="$(cd "$(dirname "$0")/.." && pwd)"
B="$(cd "$1" && pwd)"; RAW="$(realpath "$2")"; CRAW="$(realpath "$3")"
mkdir -p "$4"; W="$(cd "$4" && pwd)"
D="$R/ml/filmos"; F="$B/filmos"
rm -rf "$W/o"; mkdir -p "$W/o"; cd "$W/o"
CC="${CC:-gcc}"
X="-std=gnu11 -g -O1 -fsanitize=address,undefined -fno-sanitize=alignment -fno-builtin-powf -Wno-unused-parameter"
DF='-DFOS_POWERSHOT -DFOS_LOWMEM -DFOS_CR3 -DMF_SX70 -DMF_NO_COUNTER -DMF_ROLLS_IN_MFILM -DMF_CAMERA_KIND=CAMERA_KEYS -DMF_RAW_EXT=".CR3" -DMF_WITH_CR3'
I="-I$D/shim -I$R/src -I$R/chdk/core -I$F -I$D"
pids=()
c() { "$CC" $X "$@" & pids+=($!); }
for f in "$D"/sx_core.c "$D"/fos_cr3.c "$R"/chdk/core/mf_{port,rolls}.c "$R"/src/mfilm_{fmt,cr2,cr3,mem,roll}.c; do c -Wall $DF $I -c "$f"; done
for s in gfx film ui shelf spr pages hud print dark dev lab looks jpeg lang font; do c -w $DF -Dsnprintf=mf_snprintf -I"$F" -I"$R/chdk/core" -I"$D" -c "$F/fos_$s.c"; done
for s in eos_pages eos_dark touch tfont dial lite lens; do c -w $DF -Dsnprintf=mf_snprintf -I"$F" -I"$R/chdk/core" -c "$R/chdk/core/fos_$s.c"; done
c -Wall -Wextra -c "$R/tests/filmos_sx70_sim.c"
for p in "${pids[@]}"; do wait "$p"; done
"$CC" $X *.o -lpthread -lm -o "$W/sim"
"$CC" $X -Wall -Wextra -Wno-sign-compare -I"$R/tests/ml_fake" -I"$D" "$D/sx_io.c" "$R/tests/test_sx_io.c" -o "$W/test_sx_io"
rm -rf "$W/io"; mkdir "$W/io"; (cd "$W/io" && "$W/test_sx_io")
head -c 9000000 "$RAW" > "$W/cut.CR3"
export ASAN_OPTIONS=detect_leaks=0      # the task never ends, as on the camera

LOAD="W 4000 S 2000 S 3500 h 800"
run() {   # name, picture, script, what the log or the prints must show
    local d="$W/$1"; rm -rf "$d"; mkdir -p "$d/shots" "$d/card/DCIM/100CANON"
    cp -r "$B/card/MFILM" "$d/card/"; mkdir -p "$d/card/MFILM/ROLLS"
    cp "$RAW" "$d/card/DCIM/100CANON/IMG_0001.CR3"
    if SIM_CR3="$2" "$W/sim" "$d/card" "$d/shots" "$3" > "$d/out.txt" 2>&1 && (cd "$d/card/MFILM" && eval "$4"); then echo "ok    $1"
    else echo "FAIL  $1"; tail -5 "$d/out.txt"; return 1; fi
}
pids=()
run shelf    "$RAW"       "W 4000 !1 S 2000 !2 R R 2000 !3 I 1000 !4 D 2000 !5" "true" & pids+=($!)
run roll     "$RAW"       "$LOAD +2 +3 W 2500 S 2000 !1 S 3000 !2 D S 15000 !3 S 3000 !4" '[ $(ls PRINTS/*/*.JPG | wc -l) = 2 ]' & pids+=($!)
run craw     "$CRAW"      "$LOAD +2 W 2500 S 2000 S 3000 S 8000 !1" '! ls PRINTS/*/*.JPG 2>/dev/null && grep -q "1  IMG_0002.CR3" ROLLS/ROLL_001.TXT' & pids+=($!)
run cut      "$W/cut.CR3" "$LOAD +2 W 2500 S 2000 S 3000 S 8000 !1" '! ls PRINTS/*/*.JPG 2>/dev/null' & pids+=($!)
run stopped  "$RAW"       "$LOAD +2 +3 W 2500 S 2000 S 3000 S 800 h 1500 W 3000 !1" "true" & pids+=($!)
run settings "$RAW"       "W 4000 I 2000 !1 D 800 R 2500 M 1000 !2" '[ -s SET_A.BIN ] || [ -s SET_B.BIN ]' & pids+=($!)
bad=0; for p in "${pids[@]}"; do wait "$p" || bad=1; done
exit $bad
