#!/usr/bin/env bash
# One page of the app drawn by the real renderer, saved as a PNG: builds pp_dude_page_shot (tests/shots/page_shot.cpp)
# in a configured build folder, runs it on a virtual display and takes its window. Linux; needs Xvfb, the X utilities
# (xdpyinfo, xwininfo, xwd) and netpbm (xwdtopnm, pnmcut, pnmtopng). The page's own options follow the PNG's path
# (pp_dude_page_shot's usage):
#
#   scripts/dev/page_shot.sh --build /tmp/pp-builds/mine out.png --theme dark --scroll-to .document-block--figure \
#       document ~/notes.html
#
# --display :N picks the virtual display (default :97); one already running there is used and left running.
set -euo pipefail

build=""
display=":97"
while [[ $# -gt 0 ]]; do
  case "$1" in
    --build) build="$2"; shift 2 ;;
    --display) display="$2"; shift 2 ;;
    *) break ;;
  esac
done
if [[ -z "$build" || $# -lt 2 ]]; then
  echo "usage: $0 --build DIR [--display :N] OUT.png [page options] PAGE ARGS..." >&2
  exit 2
fi
out="$1"
shift
for tool in Xvfb xdpyinfo xwininfo xwd xwdtopnm pnmcut pnmtopng; do
  command -v "$tool" >/dev/null || { echo "$tool is missing" >&2; exit 1; }
done

timeout 1800 cmake --build "$build" --target pp_dude_page_shot >/dev/null
shot="$(find "$build" -name pp_dude_page_shot -type f -perm -u+x | head -n 1)"
[[ -n "$shot" ]] || { echo "no pp_dude_page_shot in $build" >&2; exit 1; }

xvfb_pid=""
home="$(mktemp -d)"
cleanup() {
  [[ -n "${shot_pid:-}" ]] && kill "$shot_pid" 2>/dev/null || true
  [[ -n "$xvfb_pid" ]] && kill "$xvfb_pid" 2>/dev/null || true
  rm -rf "$home"
}
trap cleanup EXIT
if ! xdpyinfo -display "$display" >/dev/null 2>&1; then
  Xvfb "$display" -screen 0 4000x4000x24 -nolisten tcp >/dev/null 2>&1 &
  xvfb_pid=$!
  sleep 1
fi

# The page reads its stdin until it closes: a FIFO held open here keeps it drawn while the picture is taken.
fifo="$home/stdin"
mkfifo "$fifo"
DISPLAY="$display" SDL_AUDIO_DRIVER=dummy XDG_DATA_HOME="$home" "$shot" "$@" <"$fifo" >"$home/out" 2>"$home/err" &
shot_pid=$!
exec 3>"$fifo"
for _ in $(seq 1 300); do
  grep -q '^ready$' "$home/out" 2>/dev/null && break
  kill -0 "$shot_pid" 2>/dev/null || { cat "$home/err" >&2; exit 1; }
  sleep 0.1
done
grep -q '^ready$' "$home/out" || { echo "the page was not drawn in 30 s" >&2; cat "$home/err" >&2; exit 1; }
# The screen's pixels where the window is: the window's own (a 32-bit visual) read with the wrong colours.
geometry="$(xwininfo -display "$display" -name pp-page-shot)"
x="$(awk '/Absolute upper-left X/ {print $4}' <<<"$geometry")"
y="$(awk '/Absolute upper-left Y/ {print $4}' <<<"$geometry")"
width="$(awk '/^ *Width:/ {print $2}' <<<"$geometry")"
height="$(awk '/^ *Height:/ {print $2}' <<<"$geometry")"
xwd -display "$display" -root -silent | xwdtopnm 2>/dev/null |
  pnmcut -left "$x" -top "$y" -width "$width" -height "$height" | pnmtopng >"$out"
exec 3>&-
wait "$shot_pid" || true
shot_pid=""
echo "$out"
