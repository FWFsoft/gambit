# Blue Zone: tester guide

You need a Windows 10 or 11 PC (64-bit) and about 20 minutes. You do not need
to build anything or use a terminal. The game is played with four people at
once, so we pick a time together.

**Fill in before you send this to a tester** (Noah or Matt):

- Download link for the Windows zip: **[DOWNLOAD LINK]**
- Tailscale invite link: **[TAILSCALE INVITE]**
- Host address: **[HOST ADDRESS]**
- Where to send feedback: **[FEEDBACK PLACE]**

## 1. Get the game

1. Download the zip from **[DOWNLOAD LINK]**. You should have a file named
   like `AlienArena-windows-....zip`. (The game is called Blue Zone; the zip
   still has the old name.)
2. Right-click the zip and pick **Extract All...**, then **Extract**. Pick a
   folder you can find again, such as the Desktop. Do not run the game from
   inside the zip: it needs the `assets` folder next to it.

You should see a folder with `Client.exe`, an `assets` folder and
`README.txt`.

## 2. Join the VPN (Tailscale)

Tailscale is a free program that puts your PC on our private network. The host
is only reachable through it.

1. Install Tailscale on Windows. Tailscale's own steps:
   [Install Tailscale on Windows](https://tailscale.com/kb/1022/install-windows).
2. Open the invite link **[TAILSCALE INVITE]** in your browser, sign in, and
   accept it. Tailscale's steps:
   [Invite any user to your tailnet](https://tailscale.com/docs/features/sharing/how-to/invite-any-user).
3. Right-click the Tailscale icon in the tray (bottom right, near the clock;
   it may be behind the `^` arrow). It should say you are connected.

If you get stuck here, ask us. Tailscale's pages change, and ours is only a
pointer.

## 3. Start the game and save the host address

1. Double-click `Client.exe`. If Windows says **Windows protected your PC**,
   click **More info**, then **Run anyway**. The build is not signed. A black
   console window opens behind the game. Leave it open.
2. At the title screen, press any key. The first time, the opening plays and
   you start the tutorial as Wade: play it, or press Esc and click **Leave to
   Main Menu**. (Every launch opens this way until you win that run.) You
   should see the home screen with the
   tiles **Play**, **Solo with AI**, **Heroes**, **Settings** and **Shop**.
3. Click **Settings**. Find **Direct** and the box **Host address**.
4. Click the box, type **[HOST ADDRESS]** (for example `100.64.0.10`), and
   press Enter. If we gave you a port other than 1234, add it: `100.64.0.10:1235`.
5. Click **Done**.

![Settings with a host address typed in](design/img/direct_settings_saved.jpg)

The address is saved. You do not type it again, even after closing the game.

## 4. Join the host

1. On the home screen click **Play**. You should see **Pick a mode**.
2. Click **Direct** ("Join a host."). The game says **Reaching [address]...**
   and the window stays alive. **Cancel** or Esc stops it.
3. When the host answers, the game window closes and opens again on
   **Select Your Character**, in the host's lobby. If you see this, you are
   in.

Training is a practice mode on your own. **Tutorial**, **Quick play** and
**Ranked** are locked ("Coming later.").

## 5. Pick a hero and wait

1. Four heroes can be played, one for each role: Zephyr (Playmaker), Mina
   (Striker), Isaac (Winger), Volgore (Defender). They have green frames.
   The rest say "Kits in development". Talk with the others so you do not all
   want the same role. A role someone else took says **Taken**.
2. Click a hero, then click **Lock in** (the bottom button).
3. Wait. The bottom of the screen says **Waiting for players: n of 4 locked
   in. The run starts when all 4 are.** The run starts by itself when four
   people have locked in. There is no Start button for testers.

## 6. Play the run

The run is one dungeon for the four of you, with a timer. The top of the
screen shows where you are, the time, and **Enemy forces** (how much of the
dungeon you have cleared). Clear packs together. Some attacks are drawn on the
floor before they land: step out of them.

If a hero goes down, only Isaac's **Rekindle** (his battle rez) can raise
them. Otherwise they are out until the next run. After a wipe, a new
run starts in a few seconds.

When the last boss falls, a ring marked **EXIT** appears in his room. Walk
into it. A short ending plays, then a planet with **Press any button to
continue**. Press a button to see how the run went (**RUN COMPLETE**), and
another to go back to the home screen. To play again, click **Play**, then
**Direct**.

Controls (the default, click to move):

| Input | What it does |
| --- | --- |
| Right-click | Walk there, or attack the enemy under the cursor |
| Q | Special |
| W | Second ability |
| Left Shift | Mobility |
| E | Core ability |
| Mouse | Aims abilities |
| Y | Lock or unlock the camera |
| Esc | Menu |

Want WASD instead? Esc, **Settings**, **Modern: WASD**. More keys are in
[PLAYTEST.md](../PLAYTEST.md).

What we want to know: is it fun, is it clear what is hitting you, and did
anything feel unfair or broken? Play it like a normal game; you do not have to
test things on purpose.

## 7. Tell us what happened

Send it to **[FEEDBACK PLACE]**. The most useful note has:

1. What you were doing (the hero you played, roughly where, what you pressed).
2. What you expected.
3. What happened instead.
4. A screenshot.

**Dying is good news for us.** When you go down, the screen says **YOU ARE
DOWN** with **WHAT HIT YOU**: the killing blow, your last 5 seconds and which
abilities were ready. Take a screenshot of that screen and send it. You can
click a downed crewmate's frame on the left to open their recap too.

How to take a screenshot on Windows:

- Press **Windows + Shift + S**, drag a box around the screen, then paste
  (Ctrl + V) into your message. Or:
- Press **Windows + PrintScreen**. The screen flickers and a file is saved in
  `Pictures > Screenshots`.

If you played alone (Training or **Solo with AI**), send it to the same place
and start with the word **SOLO**. There is a
[short template](playtest/SOLO_NOTES.md#template) to copy. We keep all solo
notes together on that page.

If the game crashes or acts strangely, also screenshot the black console
window behind it.

## If something goes wrong

| What you see | What to do |
| --- | --- |
| **No host address. Set one in Settings.** | You have not saved the address yet. Do step 3. |
| **Could not find [address]. Check the address in Settings.** | The address is wrong, or it is a name your PC does not know. Check the spelling, or use the numbers (like `100.64.0.10`) instead of a name. |
| **[address] did not answer. Is it running, and is Tailscale on?** | Check Tailscale says connected. Check the host has started the game. Then click **Direct** again. You do not need to restart. |
| **Connection lost. Trying again.** | Wait. The game retries. If it gives up (**Could not reconnect.**), click **Try again** or **Main menu**. Your hero is held while you are away. |
| **[address] stopped answering. Pick Direct to try again.** | The host went away while you were joining. Ask us, then click **Direct** again. |
| **Not an address. Use 100.64.0.10 or my-host.** | The text in Host address has a typo or a space. |
| **Could not join the host. Try Direct again.** | Click **Direct** again. If it repeats, tell us. |

Still stuck? Send a screenshot of the screen and of the black console window.

## Things that may trip you up

- Everyone must run the same build. If you cannot join but everything else
  looks right, check you have the latest zip. `VERSION.txt` in the zip says
  which one you have.
- With four people the lobby starts the run by itself. If one person has not
  locked in, the rest wait.
