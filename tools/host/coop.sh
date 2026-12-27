#!/usr/bin/env bash
# Host a co-op run from your own Linux PC, and play on it too. No root: it
# builds main, runs the server as you, and changes no system setting.
#
#   tools/host/coop.sh                 build main, start the server, print the address
#   tools/host/coop.sh --play          open the game on this PC, in admin mode
#   tools/host/coop.sh --status        is it running, which build, which address
#   tools/host/coop.sh --update        move to the newest main (ends a run in progress)
#   tools/host/coop.sh --commit <sha>  host this commit of main, to match a player's zip
#   tools/host/coop.sh --stop          stop the server
#
# Running it again is safe: a server that is up is left alone, whatever main
# has done since. For an always-on server see setup.sh. More: README.md here.
set -euo pipefail

# The pinned vcpkg, the compile step and the address come from setup.sh.
# shellcheck source=tools/host/setup.sh
source "$(dirname "${BASH_SOURCE[0]}")/setup.sh"

UNIT="gambit-coop"
SRC_DIR="${CACHE_DIR}/coop-src"      # our own clone: your checkout is never touched
COOP_BUILD="${CACHE_DIR}/coop-build"
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/gambit-coop"
PLAY_DIR="${DATA_DIR}/play"          # where the game keeps settings.ini
REPO_SLUG="FWFsoft/gambit"

coop_usage() { sed -n '2,13p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

running() { systemctl --user is-active --quiet "${UNIT}.service"; }
port_line() { ss -Hlunp "sport = :${PORT}"; }
installed_commit() { cat "${DATA_DIR}/current/VERSION" 2>/dev/null || true; }

check_tools() {
  local missing=() t
  [ "$(uname -s)" = "Linux" ] || die "This script is for Linux. Found $(uname -s)."
  [ "$(id -u)" -ne 0 ] || die "Run this as your normal user, not root."
  for t in git cmake make g++ curl zip unzip tar pkg-config autoconf automake libtoolize python3 ss ip systemd-run; do
    command -v "$t" >/dev/null || missing+=("$t")
  done
  if [ "${#missing[@]}" -gt 0 ]; then
    die "Missing: ${missing[*]}. Install them, then run this again. On Arch: sudo pacman -S --needed base-devel cmake git curl zip unzip autoconf-archive python iproute2"
  fi
  systemctl --user show-environment >/dev/null 2>&1 \
    || die "Your systemd user session is not available. Run this from your desktop session, not sudo or su."
}

# The server listens on every interface. Behind a home router that means the
# LAN and Tailscale; with a public address on this PC it would be the internet.
check_not_public() {
  local public
  public="$(ip -4 -json addr | python3 -c '
import ipaddress, json, sys
for link in json.load(sys.stdin):
    for a in link.get("addr_info", []):
        if ipaddress.ip_address(a["local"]).is_global:
            print(a["local"])')"
  [ -z "$public" ] || die "This PC has a public internet address (${public}), so the server would be open to anyone. Not starting it."
}

# fetch_source [sha]: SRC_DIR at that commit of main (default: the newest).
fetch_source() {
  local want="${1:-}" url
  url="$(git -C "${REPO_DIR}" remote get-url origin)"
  if [ ! -d "${SRC_DIR}/.git" ]; then
    mkdir -p "${CACHE_DIR}"
    git clone --quiet --no-checkout "${REPO_DIR}" "${SRC_DIR}"
  fi
  git -C "${SRC_DIR}" remote set-url origin "$url"
  say "Fetching main from ${url}"
  git -C "${SRC_DIR}" fetch --quiet origin +refs/heads/main:refs/remotes/origin/main
  COMMIT="$(git -C "${SRC_DIR}" rev-parse --verify --quiet "${want:-origin/main}^{commit}")" \
    || die "No commit '${want}' in main. Use the one in the zip's VERSION.txt."
  git -C "${SRC_DIR}" merge-base --is-ancestor "${COMMIT}" origin/main \
    || die "${want} is not on main."
  git -C "${SRC_DIR}" checkout --quiet --force --detach "${COMMIT}"
  note "This is $(git -C "${SRC_DIR}" log -1 --format='%h %s')"
}

# A release folder holds one commit's Server, Client and assets.
install_build() {
  local release="${DATA_DIR}/releases/${COMMIT}" old
  if [ ! -f "${release}/VERSION" ]; then
    rm -rf -- "${release}"
    mkdir -p "${release}"
    cp "${COOP_BUILD}/Server" "${COOP_BUILD}/Client" "${release}/"
    cp -a "${SRC_DIR}/assets" "${release}/assets"
    echo "${COMMIT}" > "${release}/VERSION"  # last: marks the folder complete
  fi
  ln -sfn "releases/${COMMIT}" "${DATA_DIR}/current"
  # Keep the three newest, and always the live one.
  # shellcheck disable=SC2012
  ls -1dt "${DATA_DIR}"/releases/* | tail -n +4 | while read -r old; do
    [ "$old" = "$release" ] || rm -rf -- "$old"
  done
}

start_server() {
  local dir="${DATA_DIR}/releases/${COMMIT}"
  # Gone at the next logout or reboot, and nothing is written to /etc.
  systemd-run --user --quiet --collect --unit="${UNIT}" \
    --description="Blue Zone co-op server (UDP ${PORT})" \
    -p WorkingDirectory="${dir}" -p KillSignal=SIGINT -p TimeoutStopSec=10 \
    -p Restart=on-failure -p RestartSec=3 -p StartLimitIntervalSec=0 \
    -p NoNewPrivileges=yes \
    "${dir}/Server" --instance
  for _ in $(seq 1 20); do
    if running && [ -n "$(port_line)" ]; then
      say "The server is running on UDP ${PORT}."
      return 0
    fi
    sleep 0.5
  done
  journalctl --user -u "${UNIT}" -n 30 --no-pager >&2 || true
  systemctl --user stop "${UNIT}.service" 2>/dev/null || true
  die "The server did not come up. See the log above."
}

# Everyone must run the same build, so say which Windows zip goes with it.
print_zip() {
  local commit short run ready
  commit="$(installed_commit)"
  short="${commit:0:7}"
  echo
  echo "This is build ${short} of main. Windows players need the zip of the same build"
  echo "(AlienArena-windows-${short}; VERSION.txt inside says the same)."
  command -v gh >/dev/null 2>&1 || return 0
  run="$(gh run list --repo "${REPO_SLUG}" --workflow build.yml --branch main --commit "${commit}" \
    --status success --limit 1 --json databaseId --jq '.[0].databaseId // empty' 2>/dev/null || true)"
  if [ -n "$run" ]; then
    echo "    Download page: https://github.com/${REPO_SLUG}/actions/runs/${run} (needs a GitHub sign-in)"
    echo "    Or fetch it here: gh run download ${run} --repo ${REPO_SLUG} --pattern 'AlienArena-windows-*'"
  else
    echo "    CI has no finished zip for it yet (about 40 minutes after a merge). Check again"
    echo "    with --status."
    ready="$(gh run list --repo "${REPO_SLUG}" --workflow build.yml --branch main --status success \
      --limit 1 --json headSha --jq '.[0].headSha // empty' 2>/dev/null || true)"
    [ -z "$ready" ] || echo "    Or host the newest build that has one: tools/host/coop.sh --commit ${ready:0:7}"
  fi
}

print_join() {
  print_address
  print_zip
  echo
  echo "Play on this PC:  tools/host/coop.sh --play"
  echo "Log:              journalctl --user -u ${UNIT} -f"
  echo "Stop:             tools/host/coop.sh --stop"
}

do_start() {  # do_start <keep|replace> [sha]
  local mode="$1" want="${2:-}"
  check_tools
  check_not_public
  if running; then
    if [ "$mode" = keep ]; then
      say "The server is already running; left alone. (--update moves it to the newest main.)"
      print_join
      return 0
    fi
  elif [ -n "$(port_line)" ]; then
    port_line >&2
    die "Another program is already using UDP ${PORT} (above). Stop it, then run this again."
  fi
  fetch_source "$want"
  if [ ! -f "${DATA_DIR}/releases/${COMMIT}/VERSION" ]; then
    setup_vcpkg
    say "Building the server and the game (long the first time, then a few minutes)"
    compile "${SRC_DIR}" "${COOP_BUILD}" Server Client
  fi
  install_build
  if running; then
    say "Restarting the server on this build (a run in progress ends here)"
    systemctl --user stop "${UNIT}.service"
  fi
  start_server
  print_join
}

# The host's own client, in admin mode so it can start with fewer than four
# people. It joins the server on this PC, whether or not this player has
# finished the tutorial.
do_play() {
  local release settings="${PLAY_DIR}/settings.ini"
  release="$(readlink -f "${DATA_DIR}/current" || true)"
  [ -x "${release}/Client" ] || die "Nothing built yet. Run tools/host/coop.sh first."
  running || die "The server is not running. Run tools/host/coop.sh first."
  mkdir -p "${PLAY_DIR}"
  ln -sfn "${release}/assets" "${PLAY_DIR}/assets"
  [ -f "$settings" ] || printf 'host=127.0.0.1\n' > "$settings"
  grep -q '^admin=true$' "$settings" || printf '\nadmin=true\n' >> "$settings"
  cd "${PLAY_DIR}"
  exec "${release}/Client" --connect "127.0.0.1:${PORT}"
}

do_coop_status() {
  if running; then say "The server is running."; print_join
  else say "The server is not running. Start it with tools/host/coop.sh"; fi
}

do_stop() {
  if running; then systemctl --user stop "${UNIT}.service"; say "Stopped."
  else say "The server was not running."; fi
}

case "${1:-start}" in
  start) do_start keep ;;
  --update) do_start replace ;;
  --commit) [ -n "${2:-}" ] || die "--commit needs a commit id"; do_start replace "$2" ;;
  --play) do_play ;;
  --status) do_coop_status ;;
  --stop) do_stop ;;
  -h | --help) coop_usage ;;
  *) coop_usage >&2; exit 2 ;;
esac
