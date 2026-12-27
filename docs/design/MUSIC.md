# Music

Which music plays when. The rules are the designer's; the code is
`MusicDirector` (`include/MusicDirector.h`, tested by
`tests/test_music_director.cpp`), played by `MusicSystem`.

## The rules

| When | Plays |
| --- | --- |
| The title screen | **First Contact**, looping for as long as the player waits |
| A first boot: the press on the title rolls into the crash | the title's **First Contact** plays on, not restarted, through the crash and into the run until the track ends (a dungeon boss cuts in, as in any run) |
| The home screen | the **lobby song**, looping. Pressing through the title crossfades to it (the existing 1.5 s fades); a home screen reached from a match or after the ending plays it too. It carries on, not restarted, into the lobby and character select and back. Settings, the Heroes page, the connection panels and the pause menu are panels over a screen and never touch it |
| After a won run | the ending's title and the run recap keep **First Contact** (one moment, as before); home then fades to the lobby song |
| Character select, the lobby, intermission between rounds | the lobby song, looping |
| The crash (the intro, then round 1) | **First Contact**, once, until it ends, wherever the crew goes: it starts with the crash intro and plays on into round 1 unbroken |
| At the crash site (the ash ground around the ship: in at 1,300 px, out past 1,700 px) | the landing zone's songs: one for Confident, one for Weakened and Alone |
| Anywhere else | the biome's songs for the crew's mood |
| The boss fight | the boss music of the biome the ship landed in; any biome's boss music if it has none |
| A run starting | the lobby song fades out (1.5 s) and the run's music fades in after it |
| Victory, defeat | fade out over 1.5 s, then stay silent until the next run or character select |

**Mood** follows the party, as the designer set it:

| Party | Confident | Weakened | Alone |
| --- | --- | --- | --- |
| 1 | always | | |
| 2 | 2 alive | | 1 |
| 3 | 3 | 2 | 1 |
| 4 | 4 | 3 or 2 | 1 |

In short: Confident while everyone stands (always, solo), Alone for the
last one standing, Weakened between.

Within a playlist the tracks shuffle, never the same one twice in a row.
Between playlists the old track fades out and the new one fades in over
1.5 s. A completed run cancels pending music and forgets its radio channels;
the next run starts First Contact from the beginning, not its old position.
Individual knockdowns still follow the party mood rules while the run continues.

Solo, Training and Direct start a new client process that lands on character
select and closes the old window, so the song cannot carry across: it starts
again, fading in, in the new process. No hand-off between processes.

The player's music volume and mute apply as they do to every track.

## Steady, not twitchy

Music must not flip every few seconds (it would if it followed every
border and every revive), so changes wait:

- **A new place** (out of the home ring, into another biome) takes 5 s of
  standing in it. A quick trip home with scrap does not change the music.
- **A worse mood** takes 1.5 s (so a teammate revived at once does not
  change it); **a better one** takes 6 s.
- **A biome with no music yet** (Plains, Arctic, Jungle, Swamp for now)
  keeps whatever was playing.

The numbers are `MusicDirector::ZONE_HOLD_S`, `WORSEN_HOLD_S`,
`IMPROVE_HOLD_S`, `LANDING_RADIUS` and `LANDING_EXIT_RADIUS`.

## The radio

Every place playlist (`<place>.<mood>`, not the lobby, First Contact or
boss music) is a channel that plays on whether anyone is tuned in, on a
clock that starts with the match. Moving between places turns the dial:
a 0.6 s fade out and in, and the new channel picks up where its song
would be by now, not from the start. A channel first heard mid-match
joins a song somewhere in its first two thirds, as if it had been on all
along. A song that ended while you were away has moved on to the
channel's next one. (SDL_mixer plays one song at a time, so the dial is a
short fade out then in, not an overlap.)

## The dungeon

Instance 0 (the run the team plays) has its own rules on top of the ones
above:

- **First Contact** opens the run, as in the arena.
- **Trash music per segment.** After First Contact, each segment plays its
  own playlist: `yard.trash` (the Yard, before the Brood Pens door),
  `brood_pens.trash` (after the second door), `altar.trash` (the Altar
  approach, after the third). The segment comes from the doors the run
  has opened. A segment with no playlist falls back to `instance.trash`,
  then to the place rules above.
- **Boss music cuts in.** While a boss is fighting (chasing or attacking
  anyone), its playlist plays: `juggernaut.boss`, `overlord.boss`,
  `colossus.boss`, `altar_fiend.boss`, else the shared `boss`. It cuts
  in over First Contact too. It holds until that boss dies, even while it
  steps out between phases, and the segment's trash music comes back 8 s
  later.

Noah's dungeon tracks (due Thu Dec 17) drop in with the importer: one
folder per segment (`The Yard`, `Brood Pens`, `The Altar`) and one per
boss (`Iron Juggernaut`, `Brood Overlord`, `Slag Colossus`,
`Altar Fiend`); no category tag needed. Until then `music.txt` points
each key at a stand-in from the old biomes, which the import replaces.

## Adding music

1. Put tracks in a folder per place, the category in brackets at the end
   of each name, as the composer delivers them:
   `Desert/High Noon Strut (Confident).mp3`, `(Weakened)`, `(Alone)`,
   `(Boss)`, `(Weakened_Alone)` for both. MP3, M4A or WAV.
2. Run `python3 tools/music/import_music.py <folder>`. It converts to OGG
   at even loudness (-16 LUFS), trims silence, writes
   `assets/music/<place>/` and the playlist file `assets/music/music.txt`,
   and lists any playlist under six minutes.
3. To move a track to another playlist, edit `music.txt` by hand: one
   `<playlist> <file>` per line.

Playlist keys: `lobby`, `first_contact`, `landing.confident`,
`landing.weakened`, `landing.alone`, `<biome>.confident`,
`<biome>.weakened`, `<biome>.alone`, `<biome>.boss`. Biome keys are the
map's (`include/Biome.h`): `plains`, `pnw`, `arctic`, `desert`, `tidal`,
`city`, `jungle`, `swamp`.

## What there is (2026-11-18)

See the importer's report (`tools/music/import_music.py`). Short of the six
minutes a category should hold: Tidal (every category, and no boss track),
PNW Alone, City Boss. First Contact (4.4 min) is longer than round 1
(2.5 min): it fades out as the intermission starts, which the designer is
happy with (2026-11-18), and does not come back in later rounds.

## Needs new music

- **Pacific Northwest (`pnw.*`) does not fit the game's tone**
  (playtest 2026-11-22, issue #56). The current tracks stay until
  replacements exist; nothing in code needs to change. To replace them,
  import the new folder with `import_music.py` and point the `pnw.*`
  lines in `music.txt` at the new files.
