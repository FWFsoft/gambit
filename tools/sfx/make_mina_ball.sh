#!/bin/sh
# Mina's ball (assets/sfx/mina/): PLACEHOLDERS built from the punches already
# in the game (assets/sfx/hit_*.ogg, CC0) and sine tones.
#   kick_N     her boot on the ball, a low thump
#   perfect_N  the same, harder, with a bright two-note ring
#   headN_1    the ball on the Nth head of a trip: each a step higher, so the
#              ear follows the bounces
#   detonate_1 her ball going off: a crack and a low boom
#   big_fuse_1 the Big One going dark: everything rushes in, then nothing.
#              Exactly BIG_FUSE_MS long
#   big_one_1  the Big One: a crack, a deeper, longer boom, and rumble
# The kicks start at the key press: the thump sits KICK_CONTACT_MS in, read
# from include/config/MinaConfig.h. Run this again after changing it.
# Needs ffmpeg.
set -eu
cd "$(dirname "$0")/../.."
OUT=assets/sfx/mina
mkdir -p "$OUT"
MS=$(sed -n 's/.* KICK_CONTACT_MS = \([0-9]*\).*/\1/p' include/config/MinaConfig.h)
[ -n "$MS" ] || { echo "no KICK_CONTACT_MS in MinaConfig.h" >&2; exit 1; }
if ffmpeg -hide_banner -encoders 2>/dev/null | grep -q libvorbis; then
  CODEC="-ac 1 -c:a libvorbis -q:a 5"
else
  CODEC="-ac 2 -c:a vorbis -strict -2 -b:a 128k"
fi
MONO="aformat=sample_fmts=flt:sample_rates=44100:channel_layouts=mono"
# in, out, pitch, gain, tone expression, delay in ms
make() {
  ffmpeg -y -loglevel error -i "$1" \
    -f lavfi -i "aevalsrc='$5':s=44100:d=0.45" \
    -filter_complex "\
[0:a]$MONO,asetrate=44100*$3,aresample=44100,volume=$4[p];\
[1:a]$MONO[t];\
[p][t]amix=inputs=2:duration=longest:normalize=0,adelay=$6,\
alimiter=limit=0.84:level=false" -ar 44100 $CODEC "$2"
}
for i in 1 2 3; do
  make "assets/sfx/hit_$i.ogg" "$OUT/kick_$i.ogg" 0.75 1.0 \
    "0.5*sin(2*PI*(60*t+4*(1-exp(-t/0.03))))*exp(-16*t)" "$MS"
  make "assets/sfx/hit_$i.ogg" "$OUT/perfect_$i.ogg" 0.7 1.2 \
    "0.5*sin(2*PI*(55*t+4*(1-exp(-t/0.03))))*exp(-13*t)+0.22*sin(2*PI*1175*t)*exp(-11*t)+0.18*sin(2*PI*1760*t)*exp(-9*t)" "$MS"
done
n=1
for note in "0.95 440" "1.05 523" "1.15 587" "1.27 698" "1.40 880"; do
  set -- $note
  make "assets/sfx/hit_$n.ogg" "$OUT/head${n}_1.ogg" "$1" 0.8 \
    "0.25*sin(2*PI*$2*t)*exp(-18*t)" 0
  n=$((n + 1))
done
# Blasts are noise and sine only.
FUSE=$(sed -n 's/.* BIG_FUSE_MS = \([0-9]*\).*/\1/p' include/config/MinaConfig.h)
[ -n "$FUSE" ] || { echo "no BIG_FUSE_MS in MinaConfig.h" >&2; exit 1; }
F=$(awk "BEGIN{print $FUSE/1000}")
synth() {  # out, expression, seconds, filter
  ffmpeg -y -loglevel error -f lavfi -i "aevalsrc='$2':s=44100:d=$3" \
    -af "$4,alimiter=limit=0.9:level=false" -ar 44100 $CODEC "$1"
}
synth "$OUT/detonate_1.ogg" "0.9*(random(0)*2-1)*exp(-38*t)+0.55*(random(1)*2-1)*exp(-7*t)*min(1,t*40)+0.95*sin(2*PI*(46*t+5*(1-exp(-t/0.05))))*exp(-5.5*t)" 0.9 "lowpass=f=2600"
synth "$OUT/big_fuse_1.ogg" "(0.55*(random(0)*2-1)+0.35*sin(2*PI*(70*t+260*t*t)))*pow(t/$F,2.2)*lt(t,$F*0.86)" "$F" "lowpass=f=3200"
synth "$OUT/big_one_1.ogg" "1.0*(random(0)*2-1)*exp(-30*t)+0.75*(random(1)*2-1)*exp(-2.4*t)*min(1,t*25)+1.0*sin(2*PI*(32*t+9*(1-exp(-t/0.08))))*exp(-2.1*t)" 2.4 "lowpass=f=1900"
echo "wrote $OUT"
