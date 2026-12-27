#!/bin/sh
# The Iron Juggernaut's fists hitting the floor in his reveal
# (assets/sfx/slam_1.ogg): a PLACEHOLDER, 1.2 s, built here from three layers
# so no download or paid service is involved:
#   - a thud: a sine falling from 95 Hz to 38 Hz, dying out in half a second;
#   - rubble: brown noise under 900 Hz, a short burst with a tail;
#   - metal: assets/sfx/ability/tint_steel_1.ogg (Kenney, CC0; already in the
#     game) slowed to 0.5 speed (so also lower).
# The final sound is Noah's; replace the file and nothing else changes.
# Needs ffmpeg.
set -eu
cd "$(dirname "$0")/../.."
OUT=assets/sfx/slam_1.ogg
if ffmpeg -hide_banner -encoders 2>/dev/null | grep -q libvorbis; then
  CODEC="-ac 1 -c:a libvorbis -q:a 5"
else
  CODEC="-ac 2 -c:a vorbis -strict -2 -b:a 128k"  # it only does stereo
fi
D=1.2
ffmpeg -y -loglevel error \
  -f lavfi -i "aevalsrc='sin(2*PI*(38*t+57*0.12*(1-exp(-t/0.12))))*min(1,t/0.004)*exp(-5.5*t)':s=44100:d=$D" \
  -f lavfi -i "anoisesrc=color=brown:amplitude=0.9:s=44100:d=$D:seed=11" \
  -i assets/sfx/ability/tint_steel_1.ogg \
  -filter_complex "\
[0:a]aformat=sample_fmts=flt:channel_layouts=mono,volume=0.95[t];\
[1:a]aformat=sample_fmts=flt:channel_layouts=mono,lowpass=f=900,volume='2.6*min(1,t/0.006)*exp(-6*t)':eval=frame[n];\
[2:a]aformat=sample_fmts=flt:channel_layouts=mono,asetrate=22050,aresample=44100,volume=0.6[m];\
[t][n][m]amix=inputs=3:duration=longest:normalize=0,\
volume=1.2,atrim=0:$D,afade=t=out:st=0.9:d=0.3,\
alimiter=limit=0.84:level=false" \
  -ar 44100 $CODEC "$OUT"
echo "wrote $OUT"
