#!/bin/sh
# The crew's "I need help" call (assets/sfx/help_ping_1.ogg), synthesised
# here rather than sourced: two rising bell tones (E5 then B5) with a short
# echo, distinct from every hit and ability sound so it is never mistaken
# for combat. Self-made, so no credit is owed. Needs ffmpeg.
set -eu
cd "$(dirname "$0")/../.."
ffmpeg -y -loglevel error -f lavfi -i "aevalsrc=\
'0.55*(sin(2*PI*659.25*t)+0.35*sin(2*PI*1318.5*t))*exp(-7*t)*lt(t,0.6)\
+0.6*(sin(2*PI*987.77*(t-0.13))+0.3*sin(2*PI*1975.5*(t-0.13)))*exp(-6*(t-0.13))*gte(t,0.13)\
+0.18*(sin(2*PI*987.77*(t-0.36)))*exp(-6*(t-0.36))*gte(t,0.36)'\
:s=44100:d=0.95" -af "afade=t=out:st=0.8:d=0.15,volume=0.9" \
  -ac 1 -c:a libvorbis -q:a 5 assets/sfx/help_ping_1.ogg
echo "wrote assets/sfx/help_ping_1.ogg"
