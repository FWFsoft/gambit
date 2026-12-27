#!/bin/bash
# Gambit couch co-op: 1 server + 2 clients on this machine, side by side,
# one game controller each. Ctrl+C stops everything.
#
#   Player 1: left window,  first controller  (keyboard + mouse also work)
#   Player 2: right window, second controller (silent, so the music and
#             effects are not doubled)
#
# Each window takes half of the screen at 16:9 and draws the game scaled to
# fit, so both fit side by side on any display.
#
#   ./scripts/couch.sh

set -e

PIDS=()

cleanup() {
    echo ""
    echo "Shutting down all processes..."
    for pid in "${PIDS[@]}"; do
        kill "$pid" 2>/dev/null || true
    done
    echo "All processes stopped."
    exit 0
}

trap cleanup SIGINT SIGTERM EXIT

if [ ! -f "build/Server" ] || [ ! -f "build/Client" ]; then
    echo "Error: Executables not found. Run 'make build' first."
    exit 1
fi

echo "Starting Gambit couch co-op..."
echo "  - 1 Server (0.0.0.0:1234)"
echo "  - Player 1: left window,  controller 1"
echo "  - Player 2: right window, controller 2"
echo ""
echo "Press Ctrl+C to stop all processes..."
echo ""

./build/Server --allow-debug &
PIDS+=($!)
sleep 1

./build/Client --connect 127.0.0.1 --controller 0 --couch-slot 0 &
PIDS+=($!)
sleep 1

SDL_AUDIODRIVER=dummy ./build/Client --connect 127.0.0.1 --controller 1 --couch-slot 1 &
PIDS+=($!)

echo ""
echo "Couch co-op running!"
echo "PIDs: ${PIDS[*]}"
echo ""

wait
