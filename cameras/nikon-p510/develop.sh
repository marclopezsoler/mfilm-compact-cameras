#!/bin/bash
# Give Nikon Coolpix P510 photos (.JPG) a film look, on a computer. Needs a C compiler
# (macOS: xcode-select --install).
#
#   [EV=0.5] develop.sh LUT_FOLDER FILM OUT_FOLDER photo.JPG [more.JPG ...]
#
# LUT_FOLDER holds LOOK00.LUT ... LOOK07.LUT (mfilm-0.2.5-tables.zip in M-Film's v0.2.5 release).
# FILM: portra400 cinestill800t ektar100 gold200 superia400 velvia50 hp5 trix400
# EV makes the prints brighter (0.5) or darker (-0.5), in stops.
set -euo pipefail
[ $# -ge 4 ] || { sed -n '2,9p' "$0" | cut -c3-; exit 2; }
lut="$1" film="$2" out="$3"; shift 3
slide=""
# Table number and exposure (stops) of each film: MF_FILMS in src/mfilm_menu.c
case "$film" in
    portra400) n=0 ev=0.3 ;;     cinestill800t) n=1 ev=0 ;;   ektar100) n=2 ev=0 ;;
    gold200) n=3 ev=0.2 ;;       superia400) n=4 ev=0.1 ;;    velvia50) n=5 ev=-0.3 slide=--slide ;;
    hp5) n=6 ev=0.2 ;;           trix400) n=7 ev=0 ;;
    *) echo "unknown film: $film" >&2; exit 2 ;;
esac
ev="$(LC_ALL=C awk -v a="$ev" -v b="${EV:-0}" 'BEGIN { print a + b }')"
[ -f "$lut/LOOK0$n.LUT" ] || { echo "no $lut/LOOK0$n.LUT" >&2; exit 1; }
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
cc -std=c99 -O2 -I"$root/src" "$root"/src/mfilm_{mem,cr2,dev_s}.c "$here/film_jpg.c" -o "$tmp/film" -lm
mkdir -p "$out"
bad=0
for f in "$@"; do
    name="$(basename "${f%.*}")"
    jpg="$out/${name}_$film.JPG"
    if "$tmp/film" "$f" "$jpg" "$lut/LOOK0$n.LUT" "$ev" $slide > /dev/null; then echo "$jpg"; else bad=1; fi
done
exit $bad
