# MILES, the Hacker: kit

Winger. A person at a keyboard: hooded, in a cream parka and respirator,
carrying the keyboard like a tray. (The AI virus is Nyx.) He has no holy
magic, never brawls and possesses nobody. This replaces the possession kit
proposed on 2026-11-29.

**DECIDED** is Noah's call from the December 2026 design session.
**PROPOSED** is a default chosen to make it playable. Every number is a first
pass and lives in `include/config/MilesConfig.h`.

## The terminal (DECIDED)

An ability key opens a command line over his head, target filled in, the
command as ghost text: `mina> save`.

- **The key is a channel.** It sets how far the line reaches and what every
  correct keystroke does.
- **The command is the payload.** It goes off on Enter, and only it goes on
  cooldown. He may type any command on any key.
- He cannot move or ping while typing. Esc cancels. Backspace past the start
  clears the target; type another name, Tab completes it.
- Right-click does nothing while typing. A setting makes it cancel.

| Key | Suggests | Each correct key | Reach | On Enter |
|---|---|---|---|---|
| Q | `save` | a small heal | anywhere | a big heal |
| W | `patch` | a shield, twice Q's heal | near | a firewall that eats the next big hit |
| E | `kill` | runs a debuff down, small heal | near | removes a debuff |
| D | `ssh` | speeds up him and the target | near | teleports him to them |
| F | `breach`, or `ddos` while it cools down | damages an enemy and cracks its defenses | near | Breached: the crew hits it harder / a burst with no cooldown |
| R | Lock In | heals every ally | anywhere | |

On a dead ally every key suggests `restore`, a battle rez (once per hero per
run). Each correct key adds to the health they rise with, less on Q.

PROPOSED: a typo stops keystroke effects for the rest of that line, though
the line can be corrected and still runs. A command on cooldown answers
`Permission denied` and does nothing. Names pay nothing. A held key counts
once. Retyping a deleted letter pays nothing. No more than 20 keys a second
count. Ally keys fill in the ally under the cursor, else the last one pinged,
else MILES.

## The Shift layer (DECIDED)

Each can also be typed by hand; they stack, each with its own cooldown.

| Key | Adds | save | patch | kill | ssh | breach / ddos | restore |
|---|---|---|---|---|---|---|---|
| S+Q | `-f` | bigger | eats a bigger hit | two debuffs* | heals the target* | deeper / bigger | more health |
| S+W | `-r` | nearby allies | nearby allies | nearby allies | speeds up allies there* | spreads | other dead nearby |
| S+E | `-l` | again, weaker | second firewall | again | hops back* | again | heals them again |
| S+D | `-b` | blast around them | blows up on the attacker | throws the debuff at enemies | arrives with a blast | blast | rise with a blast |
| S+F | `\|` | a second command on the same Enter | | | | | |
| S+R | `sudo` | runs even on cooldown | | | | | |

\* PROPOSED. `sudo` covers both piped commands but not flags' own cooldowns. A
refused line stays up, so Shift+R then Enter forces it.

## Flow State, his passive (DECIDED)

Correct keys in a row build a streak, across commands, that strengthens
keystroke effects and never payloads. A typo zeroes it, and so does opening
with Q and typing something else (the command still works; that streak starts
again on the next line). It fades when he stops. Backspace, Esc and names
leave it alone. What comes after `save |` is free.

## `ping`, his auto attack (DECIDED)

Right-click: a little damage to an enemy or a small heal to an ally. It keeps
Flow State from fading without building it. The last enemy pinged is filled
in on F.

## Lock In (DECIDED)

Eight seconds. Any key, right or wrong, heals every ally and builds the
streak. A typed command runs the moment it is complete. No cooldowns. Up
brings back the last line; Ctrl+R (or `/`, since the browser owns Ctrl+R)
searches older ones; both need Enter and bring the target, flags and pipe
back. Mashing Up and Enter is allowed on purpose. The history lasts the run.

## Keyboard only (DECIDED)

A controller cannot pick him; hero select says so.

## How it is built

- The server runs the terminal. Clients send key codes (`TerminalKey`), and
  the server answers with what every client draws (`TerminalState`) and the
  names its owner can type (`TerminalNames`). The client shows unanswered
  letters at once, so typing does not wait on the network.
- `MilesTerminal` is the line editor and parser, `MilesKit` the combat,
  `TerminalClient` the keyboard, `MilesTerminalUi` the drawing, `MilesPilot`
  the CPU, which types through the same keys at a fixed speed with typos.
- Breached is stacks of Vulnerable, so it has an icon players know and works
  with infusions. Two stacks (20%), three with `-f`; it never piles higher.

## Balance so far

CPU crews on the instance run, 32 seeds the pilot was not tuned on, MILES in
Isaac's place. MILES' kit numbers are still the first pass.

| | MILES | Isaac |
|---|---|---|
| Runs won | 20 (63%) | 31 (97%) |
| Pulls cleared of 18 | 14.1 | 17.9 |
| Damage a second | 72, plus 17 he adds to the crew's | 94, plus 2 |
| Healing a second | 23 | 28 |
| Prevented by cleansing, a run | 1,803 | 5,670 |
| Prevented by shields, a run | 3,042 | 839 |

The first pilot won 3 of 16. What changed was how he plays, not the kit:

- **He dodges.** Typing roots him, and the crew brain read that as too slow to
  get out of any telegraph, so he stood in all of them.
- **He weighs instead of running down a list.** Every line he could type is
  scored by the health it saves a second of typing, for a forecast of where
  each hero's health is going.
- **He works the keys when the command is on cooldown.** Six E keys end any
  Wound. The longest command, `restore`, pays the most keys a line, so he
  types it and presses Esc.
- **He cleans himself, and weighs his own life double.** When he dies nobody
  is healed for the rest of the run.
- **Lock In and `-r` wait for group trouble**, and Lock In re-aims.

What still beats him is poison on the whole crew at once (the Brood
Overlord). CPU crews are still never filled with MILES. The CPU types 7.5
keys a second.

## Watch in testing

- Clarity: the prompt, streak and up to six modifiers over his head, plus a
  name under everybody while he types.
- Typing a long word only for its keys (`restore` on E or W, then Esc).
- Slow typists. Opening everything with Q. `ddos` pulling him off healing.
- Repeating a piped, flagged line all through Lock In.
