# Demos with nobody playing

`tools/demo/capture.sh` records a demo of the current build for a check-in:

- **Video** (`demo.mp4`): the client plays one instance run from the crash
  site with nobody at the keys. The CPU pilot plays one hero (`--hero`,
  default Volgore) and the CPU crew the other three. It records the first
  `--minutes` of play (default 5), shown at twice real speed.
- **Contact sheet** (`contact.jpg`): 12 frames spread over the video.
- **Boss clips** (`B1_iron_juggernaut.mp4` and so on): a short clip at each
  boss, `--boss-seconds` of play (default 60, 0 skips them). The crew starts
  beside the boss (`GAMBIT_START_AT`), because a few minutes of the run only
  reach the first pulls. They add about 25 minutes to the recording.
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
tools/demo/capture.sh --out demo_out          # about 55 minutes
tools/demo/capture.sh --minutes 1 --boss-seconds 10 --out /tmp/d  # a quick look
```

It needs `ffmpeg` and an X display; with no `DISPLAY` set it starts
`Xvfb :99`. With software GL (Mesa) the game runs at about a sixth of real
time, so 5 minutes of play take about 30 minutes to record.

On Linux the client needs an SDL built with desktop GL and GLX. vcpkg
builds SDL that way only if the GL headers (`libgl-dev`, `libglx-dev`) were
installed when SDL was built. If the client says "SDL not configured with
OpenGL/GLX support", install them and rebuild SDL in vcpkg.

The client flags it uses: `--embedded --instance --autoplay <Hero>
--test-mode --record <every N frames> --quit-after <seconds of play>`.
`--quit-after` also closes the client 5 s after an instance run ends.
