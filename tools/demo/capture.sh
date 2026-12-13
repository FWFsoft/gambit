#!/usr/bin/env bash
# A demo of the game with nobody playing: the client, with its embedded
# server, plays one instance run from the crash site with the CPU pilot on
# one hero and the CPU crew on the rest, and records it. Out comes a
# folder with the video, a contact sheet, a short "what changed" list and
# a page that shows all three (tools/demo/README.md).
#
#   tools/demo/capture.sh [--minutes 5] [--hero Volgore] [--since <git ref
#                         or date>] [--out demo_out] [--boss-seconds 60]
#
# After the run it records a short clip at each boss (the crew starts beside
# it, with GAMBIT_START_AT), since a few minutes of play only reach the
# first pulls. --boss-seconds 0 skips them; each clip costs about six times
# its length.
#
# Needs a built Client (build/Client), ffmpeg, and a display: with none
# set, it starts Xvfb on :99. Software GL is slow, so the game runs at
# about a sixth of real time: 5 minutes of play take about 30 minutes.
# The video shows the start of a run; the whole route comes from the
# headless sim (build/ArenaSim, a walk from the crash site to the last
# boss room), in seconds, on the same page.
set -euo pipefail

MINUTES=5
HERO=Volgore
SINCE=""
OUT=demo_out
EVERY=10  # record every 10th frame: 6 frames per second of play
BOSS_SECONDS=60
while [[ $# -gt 0 ]]; do
  case "$1" in
    --minutes) MINUTES="$2"; shift 2 ;;
    --hero) HERO="$2"; shift 2 ;;
    --since) SINCE="$2"; shift 2 ;;
    --out) OUT="$2"; shift 2 ;;
    --boss-seconds) BOSS_SECONDS="$2"; shift 2 ;;
    *) echo "unknown argument: $1" >&2; exit 2 ;;
  esac
done

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
[[ -x build/Client ]] || { echo "build/Client is missing: build first" >&2; exit 1; }
command -v ffmpeg >/dev/null || { echo "ffmpeg is missing" >&2; exit 1; }

XVFB_PID=""
cleanup() { [[ -n "$XVFB_PID" ]] && kill "$XVFB_PID" 2>/dev/null || true; }
trap cleanup EXIT
if [[ -z "${DISPLAY:-}" ]]; then
  Xvfb :99 -screen 0 1280x720x24 >/dev/null 2>&1 &
  XVFB_PID=$!
  export DISPLAY=:99
  sleep 2
fi

rm -rf test_output "$OUT"
mkdir -p test_output "$OUT"
COMMIT="$(git rev-parse --short HEAD)"
STARTED="$(date -u +%Y-%m-%dT%H:%MZ)"
echo "demo: $HERO, up to $MINUTES min of play, at $COMMIT"
SDL_AUDIODRIVER=dummy ./build/Client --embedded --instance \
  --autoplay "$HERO" --test-mode --record "$EVERY" \
  --window-size 1280 720 --quit-after "$((MINUTES * 60))" \
  > "$OUT/client.log" 2>&1 || {
  echo "the client failed: see $OUT/client.log" >&2
  tail -20 "$OUT/client.log" >&2
  exit 1
}

FRAMES=$(ls test_output/rec_*.png 2>/dev/null | wc -l)
[[ "$FRAMES" -gt 0 ]] || { echo "no frames recorded" >&2; exit 1; }
# The whole route, headless: the crew walks it on foot and fights every
# pull (deaths on, so it shows where the crew falls, if it does).
if [[ -x build/ArenaSim ]]; then
  ./build/ArenaSim --instance --brain --walk --seed "$(date -u +%j)" \
    > "$OUT/sim.txt" 2>&1 || true
fi

# The change list, the timeline and the captions (captions.srt).
python3 tools/demo/changes.py --since "$SINCE" --out "$OUT" \
  --commit "$COMMIT" --started "$STARTED" --hero "$HERO" \
  --frames "$FRAMES" --log "$OUT/client.log" --sim "$OUT/sim.txt" \
  --events test_output/demo_events.txt
cp test_output/demo_events.txt "$OUT/" 2>/dev/null || true
# 6 frames a second of play, shown at 12: twice real speed. The opening
# card (6 s, what is new) holds the first frame; captions are burned in.
ffmpeg -loglevel error -y -framerate 12 -i test_output/rec_%05d.png \
  -c:v libx264 -preset veryfast -crf 30 -pix_fmt yuv420p \
  -vf "tpad=start_duration=6:start_mode=clone,scale=960:-2,subtitles=$OUT/captions.srt:force_style='FontName=Inter,FontSize=10,PrimaryColour=&H00FFFFFF,BackColour=&H90000000,OutlineColour=&H90000000,BorderStyle=3,Outline=3,Shadow=0,Alignment=5,MarginL=8,MarginV=8'" \
  -movflags +faststart "$OUT/demo.mp4"
# Contact sheet: 12 frames spread over the run, 4 across.
STEP=$(( (FRAMES + 11) / 12 ))
ffmpeg -loglevel error -y -i test_output/rec_%05d.png \
  -vf "select='not(mod(n\,$STEP))',scale=480:-2,tile=4x3" -frames:v 1 \
  "$OUT/contact.jpg"
cp "test_output/rec_$(printf %05d "$FRAMES").png" "$OUT/last_frame.png"

# A clip at each boss: the crew starts beside it and fights. Shown at twice
# real speed, like the run. A clip that fails is left out of the page.
if [[ "$BOSS_SECONDS" -gt 0 ]]; then
  for BOSS in B1_iron_juggernaut B2_brood_overlord B3_altar_fiend; do
    rm -rf test_output && mkdir -p test_output
    echo "demo: boss clip at $BOSS, $BOSS_SECONDS s of play"
    if SDL_AUDIODRIVER=dummy GAMBIT_START_AT="$BOSS" ./build/Client \
        --embedded --instance --autoplay "$HERO" --test-mode \
        --record "$EVERY" --window-size 1280 720 \
        --quit-after "$BOSS_SECONDS" > "$OUT/$BOSS.log" 2>&1 &&
        ls test_output/rec_00001.png >/dev/null 2>&1; then
      ffmpeg -loglevel error -y -framerate 12 -i test_output/rec_%05d.png \
        -c:v libx264 -preset veryfast -crf 30 -pix_fmt yuv420p \
        -vf "scale=960:-2" -movflags +faststart "$OUT/$BOSS.mp4" ||
        echo "demo: could not encode the $BOSS clip" >&2
    else
      echo "demo: the $BOSS clip failed: see $OUT/$BOSS.log" >&2
    fi
  done
  # The page lists whichever clips exist.
  python3 tools/demo/changes.py --since "$SINCE" --out "$OUT" \
    --commit "$COMMIT" --started "$STARTED" --hero "$HERO" \
    --frames "$FRAMES" --log "$OUT/client.log" --sim "$OUT/sim.txt" \
    --events "$OUT/demo_events.txt"
fi


echo "demo: $OUT/index.html ($FRAMES frames, $(du -h "$OUT/demo.mp4" | cut -f1) video)"
