# Host the game server

Two ways, both on UDP 1234 and both `./Server --instance`:

- **A co-op run from your own PC** (any Linux, no root): `coop.sh`, below.
- **An always-on server** (Debian / Ubuntu, a systemd service): `setup.sh`,
  the rest of this page.

## Co-op from your own PC

```bash
tools/host/coop.sh          # build main, start the server, print the address
tools/host/coop.sh --play   # open the game on this PC, in admin mode
```

The other players save the printed address in Settings and pick Play, Direct.
In your own game: Play, Direct, lock in a hero, then **Start run**; CPU heroes
take the empty roles.

- **Tailscale** is yours to install and connect; the script only prints this
  PC's Tailscale name. It changes no system setting, opens no firewall port,
  and will not start on a PC that has a public internet address.
- **Everyone needs the same build.** The script prints its commit and where
  CI's Windows zip for it is. `--commit <sha>` hosts the commit in a player's
  `VERSION.txt`.
- **Running it again is safe.** A server that is up is left alone, even if
  main has moved. `--update` moves it to the newest main and ends a run in
  progress.
- `--status`, `--stop`, and `journalctl --user -u gambit-coop -f` for the log.
  The server stops when you log out or reboot; run the script again.
- It builds main in its own clone (`~/.cache/gambit-host`), so your checkout
  is never touched. The game and its settings live in
  `~/.local/share/gambit-coop`. Delete both folders to remove everything.
- Missing build tools are named, not installed.

# The always-on service (Debian / Ubuntu)

One script builds the server, installs it as a systemd service that starts
on boot and restarts if it crashes, and prints the address testers use.

## Install

From a checkout of this repo, as your normal user (not root):

```bash
tools/host/setup.sh
```

It says what it is about to do, asks for `sudo` only for the install steps,
and ends by printing the join address and the log command. The first run
builds all dependencies (vcpkg, pinned to the same commit as CI), so expect
a long wait; later runs reuse the cache in `~/.cache/gambit-host`.

What you get:

- The server runs as `./Server --instance` (an Instance 0 run, map
  `assets/maps/instance0_rooms.tmx`, UDP port 1234), the same way PLAYTEST.md
  starts it by hand.
- It runs as a dedicated system user `gambit` (no login, no home, no sudo).
  A separate user keeps a network-facing process away from your files, and
  the unit adds sandboxing (read-only filesystem, no new privileges, a
  small syscall set, only IP sockets).
- Files live in `/opt/gambit-server/releases/<commit>-<time>/` (the binary
  and `assets/`, owned by root), with `/opt/gambit-server/current` pointing
  at the live one. The unit is `/etc/systemd/system/gambit-server.service`.
- It restarts 3 seconds after a crash and never stops retrying.
- Stop any server you started by hand first. The script refuses to install
  while another program is using UDP 1234.

The script does not install or configure Tailscale and does not open any
firewall port. It prints the address (the Tailscale IP if `tailscale` is
installed and connected, otherwise the LAN address with a note). If `ufw`
or `firewalld` is active it prints the exact command to allow UDP 1234, for
you to run. Testers must run the same commit as the server (the Windows zip
has a `VERSION.txt`; `/opt/gambit-server/current/VERSION` is the server's).

Other distros are not supported by `setup.sh` (use `coop.sh`). Debian
derivatives (Ubuntu, Mint, Pop!_OS...) work.

## Starting a run: testers and admins

The server waits until four players have locked in a hero, then starts the
run by itself. Testers see "Waiting for players: n of 4 locked in" and no
Start button. To start with 1 to 3 players (CPU heroes fill the empty
roles), the person who is running the session turns on admin mode on their
**client**: put `admin=true` in that client's `settings.ini`, or start it with
`--admin`. Any admin client that has locked in a hero gets **Start run**,
whether or not it is the first to have joined. Nothing changes on the
server or in the systemd unit, and it is a convenience, not security:
anyone who knows the line can use it.

## Password (optional)

```bash
tools/host/setup.sh --set-password      # asks for it (not shown), restarts the server
tools/host/setup.sh --remove-password   # anyone who can reach the port may join again
```

The password goes in `/etc/gambit-server/password.env` (root only, mode
0600), which the unit reads with `EnvironmentFile=`. It is never on the
command line or in the journal. Updates (`setup.sh`) leave it alone;
`--uninstall` deletes it. A password that is empty or unreadable stops the
server at start (see `journalctl -u gambit-server`) instead of leaving it
open. Players are asked for it when they pick Direct.

What it does and does not do: players prove they know it without sending it
(libsodium, Argon2id), the server drops a connection that does not answer, and
one address that keeps guessing is slowed down. It does not encrypt the game
traffic, and someone who records a join can guess the password offline
(slowly). Tailscale is still the better protection; use both.

## Update

```bash
git pull
tools/host/setup.sh
```

Running it again is the update. It builds first; only when the build
succeeds does it install the new release next to the old one, switch
`current` and restart. A failed build leaves the running server untouched.
The three newest releases are kept.

**A run in progress ends when the server restarts.** All match state lives
in the server's memory, so players are dropped back to the lobby and must
rejoin. Update between sessions.

## Stop, start, status, logs

```bash
sudo systemctl stop gambit-server        # stays stopped until you start it (or reboot)
sudo systemctl start gambit-server
sudo systemctl restart gambit-server     # ends a run in progress
tools/host/setup.sh --status             # service state and the join address
journalctl -u gambit-server -f           # live log
journalctl -u gambit-server --since today
```

To change the server flags (for example `--training`), run
`sudo systemctl edit gambit-server` and set
`ExecStart=` (empty) then `ExecStart=/opt/gambit-server/current/Server --training`.
`setup.sh` leaves such an override alone.

The hosted server refuses debug commands from clients (skip phase, god mode,
spawns, free infusions). Add `--allow-debug` to the `ExecStart=` line to
turn them on, for example on a private test server.

## Uninstall

```bash
tools/host/setup.sh --uninstall
```

Stops and disables the service, removes the unit file and
`/opt/gambit-server`, and removes the `gambit` user if the script created
it. It leaves the apt packages and the build cache alone
(`rm -rf ~/.cache/gambit-host` to reclaim the disk).

## Tested

CI runs `.github/workflows/host-setup.yml` on an Ubuntu runner (real
systemd) whenever `tools/host/**` changes: install, service active, UDP
1234 bound, a HeadlessClient joins, kill -9 and watch it restart, run the
script again (update), then uninstall and check everything is gone.
