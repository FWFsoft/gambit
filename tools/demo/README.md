# Demos with nobody playing

`tools/demo/capture.sh` records a demo of the current build for a check-in:

- **Video** (`demo.mp4`): the client plays one instance run from the crash
  site with nobody at the keys. The CPU pilot plays one hero (`--hero`,
  default Volgore) and the CPU crew the other three. It records the run to
  its end (the last boss down, or a wipe), up to `--minutes` of play
  (default 45; a full run is 20 to 30), shown at twice real speed.
- **Contact sheet** (`contact.jpg`): 12 frames spread over the video.
- **Boss clips** (`B1_iron_juggernaut.mp4` and so on): a short clip at each
  boss, `--boss-seconds` of play (default 60, 0 skips them). The crew starts
  beside the boss (`GAMBIT_START_AT`): a close look at each, whatever the
  run did.
- **Each role's moment** (`moment_mina.mp4` and so on): one clip a role,
  the pilot on that hero so the camera is on them, each captioned with what
  to watch for. Mina's opening burst and Volgore's fast pull start the crew
  by a fresh pull (`P1-03`); Isaac's save tries each boss fight in turn
  (up to 4 minutes each) until he makes one, since saves are rare; Zephyr's is a
  Toxic Atrophy chain at the Brood Overlord that he stops all three casts
  of alone. The game logs each moment it calls out on screen ("Role moment
  <kind>: hero <id> ... at <s> s") and the end of each Atrophy chain
  ("Toxic Atrophy chain ends: 3 of 3 stopped, all by hero <id> (who
  stopped each cast) at <s> s"); a clip is cut from 10 s of play before
  the first one by the piloted hero (16 s for Zephyr's, to show the whole
  chain) to 15 s after. A fight plays the same way from the same start,
  so Zephyr's tries start the crew at up to eight spots around the boss
  (`GAMBIT_START_OFFSET`) until one gives a chain he stops alone. A moment that never comes leaves its clip out, and the
  page says so. `--moments 0` skips them; `--moments-only` records just
  them, on a page of their own.
- **The whole route** (`sim.txt`): the headless sim walks the crew from the
  crash site to the last boss room and fights every pull, deaths on. It
  shows how far the build goes and where the crew falls, if it does.
- **What changed** (`CHANGES.md`): pull requests merged since the last
  check-in and design decisions logged since. The last check-in defaults to
  09:00 US Eastern on the previous weekday; `--since` takes a git date or a
  ref instead.
- **Page** (`index.html`): all of the above on one page, ready to publish.

```bash
cmake --build build --target Client ArenaSim
tools/demo/capture.sh --out demo_out          # about 20 minutes
tools/demo/capture.sh --minutes 1 --boss-seconds 10 --out /tmp/d  # a quick look
tools/demo/capture.sh --moments-only --out moments_out  # the four role clips
```

It needs `ffmpeg` and an X display; with no `DISPLAY` set it starts
`Xvfb :99`. The recording fast-forwards: the client draws only the frames
it keeps (one in ten) and does not wait for the clock, so even with
software GL (Mesa) it plays faster than real time: a 21-minute run
recorded in 14 minutes. Frames are packed into
video chunks as they come and deleted (a full run's frames would take
16 GB).

On Linux the client needs an SDL built with desktop GL and GLX. vcpkg
builds SDL that way only if the GL headers (`libgl-dev`, `libglx-dev`) were
installed when SDL was built. If the client says "SDL not configured with
OpenGL/GLX support", install them and rebuild SDL in vcpkg.

The client flags it uses: `--embedded --instance --autoplay <Hero>
--test-mode --record <every N frames> --quit-after <seconds of play>`.
`--quit-after` also closes the client 5 s after an instance run ends.
`--record` with `--quit-after` turns on the fast-forward.
