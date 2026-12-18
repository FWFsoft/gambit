#!/usr/bin/env bash
# A demo of the game with nobody playing: the client, with its embedded
# server, plays one instance run from the crash site with the CPU pilot on
# one hero and the CPU crew on the rest, and records it. Out comes a
# folder with the video, a contact sheet, a short "what changed" list and
# a page that shows all three (tools/demo/README.md).
#
#   tools/demo/capture.sh [--minutes 45] [--hero Volgore] [--since <git ref
#                         or date>] [--out demo_out] [--boss-seconds 60]
#                         [--moments 1] [--moments-only]
#
# The run plays to its end (the last boss down, or a wipe), up to --minutes
# of play: a full run is 20 to 30 minutes. After it, a short clip at each
# boss (the crew starts beside it, with GAMBIT_START_AT). --boss-seconds 0
# skips them.
#
# Then one clip per role's moment (--moments 0 skips them, --moments-only
# records only them): Mina's opening burst, Isaac's saves, Volgore's fast
# pull and Zephyr on the Brood Overlord's Toxic Atrophy chain. Each pilots
# that hero, so the camera is on them. The client logs every role moment
# ("Role moment <kind>: hero <id>"); the clip is cut around the first one
# by the piloted hero (id 1), from 10 s of play before it to 15 s after. Saves are rare, so
# Isaac's clip tries each boss fight in turn until he makes one.
#
# Needs a built Client (build/Client), ffmpeg, and a display: with none
# set, it starts Xvfb on :99. The recording fast-forwards (only the frames
# it keeps are drawn), so it runs faster than real time even with
# software GL: a 21-minute run recorded in 14 minutes. Frames are packed into video as
# they come (1.3 MB each; a full run would need 16 GB of them). The
# headless sim's walk of the whole route (build/ArenaSim) is on the same
# page.
set -euo pipefail

MINUTES=45
HERO=Volgore
SINCE=""
OUT=demo_out
EVERY=10  # record every 10th frame: 6 frames per second of play
BOSS_SECONDS=60
MOMENTS=1
MOMENTS_ONLY=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --minutes) MINUTES="$2"; shift 2 ;;
    --hero) HERO="$2"; shift 2 ;;
    --since) SINCE="$2"; shift 2 ;;
    --out) OUT="$2"; shift 2 ;;
    --boss-seconds) BOSS_SECONDS="$2"; shift 2 ;;
    --moments) MOMENTS="$2"; shift 2 ;;
    --moments-only) MOMENTS=1; MOMENTS_ONLY=1; shift ;;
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
[[ "$MOMENTS_ONLY" -eq 1 ]] ||
  echo "demo: $HERO, the run to its end (up to $MINUTES min of play), at $COMMIT"

# Pack frames NEXT.. into a video chunk, then delete them. Every 50th
# frame is kept for the contact sheet, and the newest for last_frame.png.
CHUNKS="$OUT/chunks"
SAMPLES="$OUT/samples"
mkdir -p "$CHUNKS" "$SAMPLES"
NEXT=1
pack() {  # pack frames NEXT..$1
  local last=$1
  [[ "$last" -ge "$NEXT" ]] || return 0
  local n
  for ((n = NEXT; n <= last; n++)); do
    if (( n % 50 == 1 )); then
      cp "test_output/rec_$(printf %05d "$n").png" "$SAMPLES/" 2>/dev/null || true
    fi
  done
  ffmpeg -loglevel error -y -framerate 12 -start_number "$NEXT" \
    -i test_output/rec_%05d.png -frames:v "$((last - NEXT + 1))" \
    -c:v libx264 -preset veryfast -crf 26 -pix_fmt yuv420p -vf "scale=960:-2" \
    "$CHUNKS/$(printf %05d "$NEXT").mp4"
  cp "test_output/rec_$(printf %05d "$last").png" "$OUT/last_frame.png"
  for ((n = NEXT; n <= last; n++)); do
    rm -f "test_output/rec_$(printf %05d "$n").png"
  done
  NEXT=$((last + 1))
}
# The newest whole frame: the client writes each one under a temporary
# name and renames it, so every rec_*.png is complete.
newest() {
  local f
  f=$(ls test_output/rec_*.png 2>/dev/null | tail -1 || true)
  [[ -n "$f" ]] && basename "$f" .png | sed 's/rec_0*//' || echo 0
}

# One role's moment: moment <name> <hero> <start spawn or ""> <cue or 0>
# <most seconds of play> [seconds before the cue] [start offset "dx,dy"].
# The cue is the start of the log line that marks the moment, which ends
# "at <s> s" (the piloted hero is hero 1). Cue 0: no moment to wait for,
# the whole clip. Otherwise the client is stopped 15 s of play after the
# moment, and the clip is cut from 10 s (or the given seconds) before it,
# or the start. Frames are 6 a second of play.
moment() {
  local name=$1 hero=$2 at=$3 kind=$4 secs=$5 before=${6:-10} off=${7:-}
  local log="$OUT/moment_$name.log" from=1 to=0 t
  rm -rf test_output && mkdir -p test_output
  echo "demo: $name's moment ($hero), up to $secs s of play${off:+, start offset $off}"
  GAMBIT_START_AT="$at" GAMBIT_START_OFFSET="$off" SDL_AUDIODRIVER=dummy \
    ./build/Client --embedded \
    --instance --autoplay "$hero" --test-mode --record "$EVERY" \
    --window-size 1280 720 --quit-after "$secs" > "$log" 2>&1 &
  local pid=$!
  while kill -0 "$pid" 2>/dev/null; do
    sleep 2
    [[ "$kind" != 0 ]] || continue
    if [[ "$to" -eq 0 ]]; then
      t=$(grep -m1 -oE "$kind.* at [0-9.]+ s" "$log" |
          sed -E 's/.* at ([0-9.]+) s/\1/' || true)
      [[ -n "$t" ]] || continue
      from=$(awk -v t="$t" -v b="$before" 'BEGIN { f = int((t - b) * 6); print (f < 1 ? 1 : f) }')
      to=$(awk -v t="$t" 'BEGIN { print int(t * 6) + 90 }')
      echo "demo: $name's moment at $t s of play"
    fi
    if [[ "$(newest)" -ge "$to" ]]; then kill "$pid" 2>/dev/null || true; fi
  done
  wait "$pid" 2>/dev/null || true
  if [[ "$kind" != 0 && "$to" -eq 0 ]]; then
    echo "demo: no $name moment in $secs s of play: no clip" >&2
    return 0
  fi
  local last
  last=$(newest)
  [[ "$kind" != 0 && "$to" -lt "$last" ]] && last=$to
  [[ "$last" -gt "$from" ]] || { echo "demo: the $name clip has no frames" >&2; return 0; }
  ffmpeg -loglevel error -y -framerate 12 -start_number "$from" \
    -i test_output/rec_%05d.png -frames:v "$((last - from + 1))" \
    -c:v libx264 -preset veryfast -crf 28 -pix_fmt yuv420p \
    -vf "scale=960:-2" -movflags +faststart "$OUT/moment_$name.mp4" ||
    echo "demo: could not encode the $name clip" >&2
}
moments() {
  [[ "$MOMENTS" -gt 0 ]] || return 0
  moment mina Mina P1-03_hexer_1 "Role moment 1: hero 1 " 60
  moment volgore Volgore P1-03_hexer_1 "Role moment 3: hero 1 " 60
  # Saves are rare (none in 20 minutes of the route once): the boss fights,
  # where the crew takes the most damage, until one comes.
  for at in B2_brood_overlord B3_altar_fiend B1_iron_juggernaut; do
    [[ -f "$OUT/moment_isaac.mp4" ]] && break
    moment isaac Isaac "$at" "Role moment 2: hero 1 " 240
  done
  # Zephyr's: a Toxic Atrophy chain he stops all three casts of himself
  # (most chains, not all: a crewmate's kick or a landed cast spoils it).
  # A fight goes the same way each time from the same start, so each try
  # starts the crew somewhere else around the boss.
  for off in 0,-260 260,0 -260,0 0,260 180,-180 -180,180 -180,-180 180,180; do
    [[ -f "$OUT/moment_zephyr.mp4" ]] && break
    moment zephyr Zephyr B2_brood_overlord \
      "Toxic Atrophy chain ends: 3 of 3 stopped, all by hero 1 " 150 16 "$off"
  done
}

if [[ "$MOMENTS_ONLY" -eq 1 ]]; then
  rmdir "$CHUNKS" "$SAMPLES"
  moments
  python3 tools/demo/changes.py --moments-only --out "$OUT" \
    --commit "$COMMIT" --started "$STARTED"
  echo "demo: $OUT/index.html (role moments)"
  exit 0
fi

SDL_AUDIODRIVER=dummy ./build/Client --embedded --instance \
  --autoplay "$HERO" --test-mode --record "$EVERY" \
  --window-size 1280 720 --quit-after "$((MINUTES * 60))" \
  > "$OUT/client.log" 2>&1 &
CLIENT=$!
while kill -0 "$CLIENT" 2>/dev/null; do
  sleep 20
  LAST=$(newest)
  # Leave the newest few: the client may still be writing the next one.
  if [[ "$LAST" -ge $((NEXT + 300)) ]]; then pack $((LAST - 2)); fi
done
wait "$CLIENT" || {
  echo "the client failed: see $OUT/client.log" >&2
  tail -20 "$OUT/client.log" >&2
  exit 1
}
pack "$(newest)"
FRAMES=$((NEXT - 1))
[[ "$FRAMES" -gt 0 ]] || { echo "no frames recorded" >&2; exit 1; }
ls "$CHUNKS"/*.mp4 | sed "s|.*/|file '|; s|\$|'|" > "$CHUNKS/list.txt"
ffmpeg -loglevel error -y -f concat -safe 0 -i "$CHUNKS/list.txt" -c copy \
  "$OUT/run_raw.mp4"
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
ffmpeg -loglevel error -y -i "$OUT/run_raw.mp4" \
  -c:v libx264 -preset veryfast -crf 30 -pix_fmt yuv420p \
  -vf "tpad=start_duration=6:start_mode=clone,subtitles=$OUT/captions.srt:force_style='FontName=Inter,FontSize=10,PrimaryColour=&H00FFFFFF,BackColour=&H90000000,OutlineColour=&H90000000,BorderStyle=3,Outline=3,Shadow=0,Alignment=5,MarginL=8,MarginV=8'" \
  -movflags +faststart "$OUT/demo.mp4"
rm -rf "$CHUNKS" "$OUT/run_raw.mp4"
# Contact sheet: 12 of the kept frames spread over the run, 4 across.
mapfile -t KEPT < <(ls "$SAMPLES"/rec_*.png)
SHEET="$OUT/sheet"
mkdir -p "$SHEET"
for ((k = 0; k < 12; k++)); do
  i=$(( k * (${#KEPT[@]} - 1) / 11 ))
  cp "${KEPT[$i]}" "$SHEET/$(printf %02d "$k").png"
done
ffmpeg -loglevel error -y -framerate 1 -i "$SHEET/%02d.png" \
  -vf "scale=480:-2,tile=4x3" -frames:v 1 "$OUT/contact.jpg"
rm -rf "$SHEET" "$SAMPLES"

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
fi
moments
if [[ "$BOSS_SECONDS" -gt 0 || "$MOMENTS" -gt 0 ]]; then
  # The page lists whichever clips exist.
  python3 tools/demo/changes.py --since "$SINCE" --out "$OUT" \
    --commit "$COMMIT" --started "$STARTED" --hero "$HERO" \
    --frames "$FRAMES" --log "$OUT/client.log" --sim "$OUT/sim.txt" \
    --events "$OUT/demo_events.txt"
fi


echo "demo: $OUT/index.html ($FRAMES frames, $(du -h "$OUT/demo.mp4" | cut -f1) video)"
