# Host the game server as a service (Debian / Ubuntu)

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
  `assets/maps/instance0.tmx`, UDP port 1234), the same way PLAYTEST.md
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

Other distros are not supported yet: the script stops with a message. Debian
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
