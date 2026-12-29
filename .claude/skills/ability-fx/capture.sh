#!/bin/bash
# Records a move in the real game, one PNG per frame.
#   capture.sh <name> <hero> <script.txt> <seconds> [every N frames, 1]
# Frames: $OUT/<name>/test_output/rec_00001.png ... (OUT: a scratch folder,
# default /tmp/ability-fx). Runs in its own folder, so several can go at once.
# MODE=--instance records on the real map instead of the training room.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
NAME=$1 HERO=$2 SCRIPT=$(realpath "$3") SECONDS_LONG=$4 EVERY=${5:-1}
[[ $NAME =~ ^[A-Za-z0-9_-]+$ ]] || { echo "name: letters, digits, - and _"; exit 1; }
DIR=${OUT:-/tmp/ability-fx}/$NAME
mkdir -p "$DIR/test_output"
rm -f "$DIR"/test_output/rec_*.png
ln -sfn "$ROOT/assets" "$DIR/assets"
ln -sfn "$ROOT/build" "$DIR/build"
cp "$SCRIPT" "$DIR/test_input.txt"
cd "$DIR"
SDL_AUDIODRIVER=dummy timeout 110 xvfb-run -a -s "-screen 0 1280x720x24" \
  "$ROOT/build/Client" --embedded ${MODE:---training} --autoplay "$HERO" \
  --scripted --test-mode --record "$EVERY" --window-size 1280 720 \
  --quit-after "$SECONDS_LONG" > log.txt 2>&1 || echo "client exit $? (see $DIR/log.txt)"
echo "$DIR: $(find test_output -name 'rec_*.png' | wc -l) frames"
