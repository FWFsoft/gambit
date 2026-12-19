#!/bin/sh
# The Altar Fiend's roar (assets/sfx/roar_1.ogg): a PLACEHOLDER, 1.8 s, built
# here from three layers so no download or paid service is involved:
#   - a growl: a falling sawtooth (112 Hz sliding to 62 Hz, six harmonics),
#     chopped at 26 Hz so it grinds, swelling in 0.15 s and dying out slowly;
#   - breath: brown noise, band-limited to 200-1800 Hz, the same envelope;
#   - texture: assets/sfx/ability/tint_fire_1.ogg (Kenney, CC0; already in the
#     game) slowed to 0.6 speed (so also lower), under the rest.
# 44.1 kHz (mono; stereo with ffmpeg's own encoder, same sound), peak about -1.5 dBFS. The final roar is Noah's; replace the
# file and nothing else changes. Needs ffmpeg.
set -eu
cd "$(dirname "$0")/../.."
OUT=assets/sfx/roar_1.ogg
# libvorbis when this ffmpeg has it, else ffmpeg's own (experimental) Vorbis.
if ffmpeg -hide_banner -encoders 2>/dev/null | grep -q libvorbis; then
  CODEC="-ac 1 -c:a libvorbis -q:a 5"
else
  CODEC="-ac 2 -c:a vorbis -strict -2 -b:a 128k"  # it only does stereo
fi
D=1.8
# phase of the falling pitch: 2*pi*(112 t - 31.5 t^2)
PH="2*PI*(112*t-31.5*t*t)"
GROWL="aevalsrc='(sin($PH)+0.5*sin(2*$PH)+0.33*sin(3*$PH)+0.25*sin(4*$PH)+0.2*sin(5*$PH)+0.16*sin(6*$PH))*(0.65+0.35*sin(2*PI*26*t))*min(1,t/0.15)*exp(-1.1*max(0,t-0.35))':s=44100:d=$D"
ffmpeg -y -loglevel error \
  -f lavfi -i "$GROWL" \
  -f lavfi -i "anoisesrc=color=brown:amplitude=0.9:s=44100:d=$D:seed=7" \
  -i assets/sfx/ability/tint_fire_1.ogg \
  -filter_complex "\
[0:a]aformat=sample_fmts=flt:channel_layouts=mono,volume=0.55[g];\
[1:a]aformat=sample_fmts=flt:channel_layouts=mono,highpass=f=200,lowpass=f=1800,volume='3.0*min(1,t/0.1)*exp(-1.6*max(0,t-0.3))':eval=frame[n];\
[2:a]aformat=sample_fmts=flt:channel_layouts=mono,asetrate=26460,aresample=44100,volume=0.8[f];\
[g][n][f]amix=inputs=3:duration=longest:normalize=0,\
volume=1.3,atrim=0:$D,afade=t=in:d=0.04,afade=t=out:st=1.45:d=0.35,\
alimiter=limit=0.84:level=false" \
  -ar 44100 $CODEC "$OUT"
echo "wrote $OUT"
