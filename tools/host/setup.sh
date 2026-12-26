#!/usr/bin/env bash
# Install, update or remove the Blue Zone game server as a systemd service.
#
#   tools/host/setup.sh               install, or update if already installed
#   tools/host/setup.sh --uninstall   remove what this script installed
#   tools/host/setup.sh --status      show the service and the join address
#   tools/host/setup.sh --set-password     ask for a host password and restart
#   tools/host/setup.sh --remove-password  go back to a server anyone can join
#   tools/host/setup.sh --help
#
# Run it as your normal user from a checkout of the repo (it uses sudo only
# for the steps that need root). See tools/host/README.md.
set -euo pipefail

# --- settings ---------------------------------------------------------------
# Keep in step with the vcpkgGitCommitId in .github/workflows/build.yml.
VCPKG_COMMIT="93ad765c7b66ab9ce97469ec23a90b15c3a14ee5"
SERVICE_NAME="gambit-server"
SERVICE_USER="gambit"
INSTALL_DIR="/opt/gambit-server"
UNIT_PATH="/etc/systemd/system/${SERVICE_NAME}.service"
# The optional host password, read by the unit (EnvironmentFile). Root-owned,
# mode 0600. Updates and reinstalls leave it alone; only --uninstall and
# --remove-password delete it.
PASSWORD_DIR="/etc/gambit-server"
PASSWORD_FILE="${PASSWORD_DIR}/password.env"
PORT=1234
KEEP_RELEASES=3
CACHE_DIR="${GAMBIT_HOST_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/gambit-host}"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "${SCRIPT_DIR}/../.." && pwd)"

say() { printf '\n==> %s\n' "$*"; }
note() { printf '    %s\n' "$*"; }
die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

SUDO=()
if [ "$(id -u)" -ne 0 ]; then SUDO=(sudo); fi
as_root() { "${SUDO[@]}" "$@"; }

usage() { sed -n '2,12p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

# --- checks -----------------------------------------------------------------
check_platform() {
  [ "$(uname -s)" = "Linux" ] || die "This script is for Linux. Found $(uname -s)."
  [ -r /etc/os-release ] || die "Cannot read /etc/os-release, so I cannot tell the distro."
  # shellcheck disable=SC1091
  . /etc/os-release
  case " ${ID:-} ${ID_LIKE:-} " in
    *" debian "* | *" ubuntu "*) ;;
    *) die "Unsupported distro '${ID:-unknown}'. Debian and Ubuntu (and derivatives) are supported. On another distro, host from your own account with tools/host/coop.sh." ;;
  esac
  [ -d /run/systemd/system ] || die "systemd is not running as init on this machine, so a service cannot be set up. (In a container, start it with systemd as PID 1.)"
  command -v systemctl >/dev/null || die "systemctl not found."
  command -v sudo >/dev/null || [ "$(id -u)" -eq 0 ] || die "sudo is needed for the install steps and was not found."
  if [ "$(id -u)" -eq 0 ] && [ -z "${GAMBIT_ALLOW_ROOT:-}" ]; then
    die "Run this as your normal user, not root (it asks for sudo when needed). To build as root anyway, set GAMBIT_ALLOW_ROOT=1."
  fi
  [ -f "${REPO_DIR}/CMakeLists.txt" ] && [ -d "${REPO_DIR}/assets" ] || die "Cannot find the game repo at ${REPO_DIR}."
}

# Who is listening on the game port, as ss prints it (empty: nobody).
port_holder() { as_root ss -Hlunp "sport = :${PORT}" 2>/dev/null || true; }

# True when the service itself, not some other process, holds the port.
service_holds_port() {
  local pid
  pid="$(systemctl show -p MainPID --value "${SERVICE_NAME}.service" 2>/dev/null || true)"
  [ -n "$pid" ] && [ "$pid" != "0" ] && port_holder | grep -q "pid=${pid},"
}

# A server started by hand would keep the service from getting the port.
check_port() {
  local holder
  holder="$(port_holder)"
  if [ -n "$holder" ] && ! service_holds_port; then
    printf '%s\n' "$holder" >&2
    die "Another program is already using UDP ${PORT} (above). If it is a game server you started by hand, stop it, then run this again."
  fi
}

# --- address ----------------------------------------------------------------
# This machine's full Tailscale name (my-pc.my-net.ts.net), or nothing when
# Tailscale is not connected or its network has no MagicDNS.
tailscale_name() {
  tailscale status --json 2>/dev/null | python3 -c '
import json, sys
s = json.load(sys.stdin)
if s.get("BackendState") == "Running" and (s.get("CurrentTailnet") or {}).get("MagicDNSEnabled"):
    print((s.get("Self") or {}).get("DNSName", "").rstrip("."))
' 2>/dev/null || true
}

print_address() {
  local ts_ip="" ts_name="" lan_ip=""
  if command -v tailscale >/dev/null 2>&1; then
    ts_ip="$(tailscale ip -4 2>/dev/null | head -n1 || true)"
    ts_name="$(tailscale_name)"
  fi
  if [ -z "$ts_ip" ] && command -v ip >/dev/null 2>&1; then
    lan_ip="$(ip -4 route get 1.1.1.1 2>/dev/null | sed -n 's/.* src \([0-9.]*\).*/\1/p' | head -n1 || true)"
  fi
  echo
  echo "Testers join with this address:"
  if [ -n "$ts_ip" ]; then
    [ -z "$ts_name" ] || echo "    ${ts_name}        (Tailscale name)"
    echo "    ${ts_ip}        (Tailscale address: use it if the name is not found)"
    echo "    Windows: Client.exe, Settings, Host address: ${ts_name:-$ts_ip}, then Play, Direct"
    echo "    Linux/Mac: ./build/Client --connect ${ts_ip}"
  elif [ -n "$lan_ip" ]; then
    echo "    ${lan_ip}        (LAN address)"
    echo "    NOTE: Tailscale is not installed or not connected here, so this address"
    echo "    only works for players on the same local network. Testers on the Tailscale"
    echo "    network need this machine connected to it (tailscale up), then re-run"
    echo "    '$0 --status' for the address."
  else
    echo "    (could not work out an address; run 'ip addr' or 'tailscale ip -4')"
  fi
}

print_firewall_hint() {
  if command -v ufw >/dev/null 2>&1 && as_root ufw status 2>/dev/null | grep -q '^Status: active'; then
    echo
    echo "ufw is active. This script did not change it. If testers cannot connect, allow the game port:"
    echo "    sudo ufw allow ${PORT}/udp"
    echo "  or only from Tailscale:"
    echo "    sudo ufw allow in on tailscale0 to any port ${PORT} proto udp"
  elif command -v firewall-cmd >/dev/null 2>&1 && as_root firewall-cmd --state >/dev/null 2>&1; then
    echo
    echo "firewalld is running. This script did not change it. If testers cannot connect, allow the game port:"
    echo "    sudo firewall-cmd --permanent --add-port=${PORT}/udp && sudo firewall-cmd --reload"
  else
    echo
    echo "No active ufw or firewalld found; UDP ${PORT} should be reachable (check any other firewall or router yourself)."
  fi
}

# --- build ------------------------------------------------------------------
install_build_deps() {
  say "Installing build dependencies with apt (sudo). Same package set as CI."
  as_root apt-get update
  as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential cmake git curl zip unzip tar ca-certificates pkg-config \
    libx11-dev libxft-dev libxext-dev libwayland-dev libxkbcommon-dev \
    libegl1-mesa-dev libibus-1.0-dev autoconf autoconf-archive automake \
    libtool libltdl-dev python3
}

setup_vcpkg() {
  VCPKG_DIR="${CACHE_DIR}/vcpkg"
  say "Preparing vcpkg at the pinned commit ${VCPKG_COMMIT:0:10} (${VCPKG_DIR})"
  mkdir -p "${CACHE_DIR}"
  if [ ! -d "${VCPKG_DIR}/.git" ]; then
    git clone https://github.com/microsoft/vcpkg.git "${VCPKG_DIR}"
  fi
  if [ "$(git -C "${VCPKG_DIR}" rev-parse HEAD)" != "${VCPKG_COMMIT}" ]; then
    git -C "${VCPKG_DIR}" fetch origin "${VCPKG_COMMIT}" 2>/dev/null || git -C "${VCPKG_DIR}" fetch origin
    git -C "${VCPKG_DIR}" checkout --quiet "${VCPKG_COMMIT}"
  fi
  if [ ! -x "${VCPKG_DIR}/vcpkg" ]; then
    "${VCPKG_DIR}/bootstrap-vcpkg.sh" -disableMetrics
  fi
}

# compile <source dir> <build dir> <target>...
compile() {
  local src="$1" build="$2" jobs mem_gb
  shift 2
  jobs="$(nproc)"
  mem_gb="$(awk '/MemAvailable/ {printf "%d", $2/1048576}' /proc/meminfo)"
  # About 1.5 GB per compile job keeps small machines from running out of memory.
  if [ "$mem_gb" -lt $((jobs * 3 / 2)) ]; then jobs=$(( mem_gb * 2 / 3 )); fi
  if [ "$jobs" -lt 1 ]; then jobs=1; fi
  # No Groot2 publisher on a host: it needs ZeroMQ and the server does not.
  cmake -S "${src}" -B "${build}" \
    -DCMAKE_TOOLCHAIN_FILE="${VCPKG_DIR}/scripts/buildsystems/vcpkg.cmake" \
    -DGAMBIT_WITH_GROOT=OFF
  cmake --build "${build}" --target "$@" --parallel "${jobs}"
}

build_server() {
  BUILD_DIR="${CACHE_DIR}/build"
  say "Building the server (this takes a while the first time; later updates reuse the cache)"
  compile "${REPO_DIR}" "${BUILD_DIR}" Server
  [ -x "${BUILD_DIR}/Server" ] || die "Build finished but ${BUILD_DIR}/Server is missing."
}

# --- install / swap ---------------------------------------------------------
commit_id() {
  git -C "${REPO_DIR}" rev-parse --short=10 HEAD 2>/dev/null || date +%Y%m%d%H%M%S
}

render_unit() {
  sed -e "s|@INSTALL_DIR@|${INSTALL_DIR}|g" -e "s|@SERVICE_USER@|${SERVICE_USER}|g" \
    -e "s|@PASSWORD_FILE@|${PASSWORD_FILE}|g" \
    "${SCRIPT_DIR}/gambit-server.service"
}

install_release() {
  local id release tmp_unit
  id="$(commit_id)-$(date +%Y%m%d%H%M%S)"
  release="${INSTALL_DIR}/releases/${id}"
  say "Installing release ${id} to ${release} (sudo)"

  if ! getent passwd "${SERVICE_USER}" >/dev/null; then
    note "Creating the system user '${SERVICE_USER}' (no login, no home) to run the server."
    as_root useradd --system --no-create-home --home-dir /nonexistent \
      --shell /usr/sbin/nologin --user-group "${SERVICE_USER}"
    as_root install -d -m 0755 "${INSTALL_DIR}"
    as_root touch "${INSTALL_DIR}/.created-user"
  fi
  as_root install -d -m 0755 "${INSTALL_DIR}" "${INSTALL_DIR}/releases" "${release}"
  as_root install -m 0755 "${BUILD_DIR}/Server" "${release}/Server"
  as_root cp -a "${REPO_DIR}/assets" "${release}/assets"
  as_root install -m 0644 "${SCRIPT_DIR}/README.md" "${release}/README-host.md"
  printf '%s\n' "$(git -C "${REPO_DIR}" rev-parse HEAD 2>/dev/null || echo unknown)" \
    | as_root tee "${release}/VERSION" >/dev/null
  as_root chown -R root:root "${release}"
  as_root touch "${INSTALL_DIR}/.installed-by-setup-sh"

  tmp_unit="$(mktemp)"
  render_unit > "${tmp_unit}"
  as_root install -m 0644 "${tmp_unit}" "${UNIT_PATH}"
  rm -f "${tmp_unit}"

  # Atomic swap: the new build is fully in place before the link moves.
  as_root ln -sfn "${release}" "${INSTALL_DIR}/current.new"
  as_root mv -T "${INSTALL_DIR}/current.new" "${INSTALL_DIR}/current"

  say "Starting the service (a run in progress on an older server ends at this restart)"
  as_root systemctl daemon-reload
  as_root systemctl enable "${SERVICE_NAME}.service" >/dev/null
  as_root systemctl restart "${SERVICE_NAME}.service"

  # Drop old releases, keeping the newest few (and always the current one).
  # shellcheck disable=SC2012
  ls -1dt "${INSTALL_DIR}"/releases/* 2>/dev/null | tail -n +$((KEEP_RELEASES + 1)) | while read -r old; do
    [ "$old" = "$release" ] || as_root rm -rf -- "$old"
  done
}

verify_running() {
  for _ in 1 2 3 4 5 6 7 8 9 10; do
    if systemctl is-active --quiet "${SERVICE_NAME}.service" \
      && service_holds_port; then
      say "The server is running and listening on UDP ${PORT}."
      return 0
    fi
    sleep 1
  done
  echo "Recent log:" >&2
  as_root journalctl -u "${SERVICE_NAME}" -n 30 --no-pager >&2 || true
  die "The service did not come up. See the log above (journalctl -u ${SERVICE_NAME})."
}

# --- commands ---------------------------------------------------------------
do_install() {
  check_platform
  cat <<MSG
This will:
  1. install build tools with apt (sudo)
  2. build the game server from ${REPO_DIR} (commit $(commit_id)) as $(id -un)
  3. install it to ${INSTALL_DIR} and run it as the system user '${SERVICE_USER}'
  4. enable the systemd service '${SERVICE_NAME}' (starts on boot, restarts on crash)
It does not touch Tailscale or any firewall. If the build fails, a running server is left alone.
MSG
  check_port
  install_build_deps
  setup_vcpkg
  build_server
  check_port  # again: the build takes long enough for one to be started
  install_release
  verify_running
  print_address
  print_firewall_hint
  echo
  echo "Logs:   journalctl -u ${SERVICE_NAME} -f"
  echo "Update: git pull && tools/host/setup.sh"
}

do_uninstall() {
  check_platform
  if [ ! -e "${INSTALL_DIR}/.installed-by-setup-sh" ] && [ ! -e "${UNIT_PATH}" ]; then
    say "Nothing to remove: ${SERVICE_NAME} is not installed."
    return 0
  fi
  say "Removing the ${SERVICE_NAME} service, ${INSTALL_DIR} and the unit file (sudo)"
  as_root systemctl disable --now "${SERVICE_NAME}.service" 2>/dev/null || true
  as_root rm -f "${UNIT_PATH}"
  as_root rm -rf -- "${PASSWORD_DIR}"
  as_root systemctl daemon-reload
  as_root systemctl reset-failed "${SERVICE_NAME}.service" 2>/dev/null || true
  local created_user=""
  [ -e "${INSTALL_DIR}/.created-user" ] && created_user=1
  as_root rm -rf -- "${INSTALL_DIR}"
  if [ -n "$created_user" ] && getent passwd "${SERVICE_USER}" >/dev/null; then
    note "Removing the system user '${SERVICE_USER}' this script created."
    as_root userdel "${SERVICE_USER}" 2>/dev/null || true
  fi
  say "Uninstalled."
  note "Left alone: apt packages, and the build cache in ${CACHE_DIR} (safe to delete: rm -rf '${CACHE_DIR}')."
}

# Asks for the password (not shown, not kept in the shell history or a
# process list) and writes it where the unit reads it. From a pipe it reads
# one line, for scripts. Then restarts: a run in progress ends.
do_set_password() {
  check_platform
  [ -e "${UNIT_PATH}" ] || die "The server is not installed yet. Run tools/host/setup.sh first."
  local pw="" file_text
  if [ -t 0 ]; then
    read -r -s -p "New host password: " pw
    echo
  else
    IFS= read -r pw || true
  fi
  [ -n "$pw" ] || die "No password given, nothing changed."
  [ "${#pw}" -le 128 ] || die "That password is longer than 128 characters."
  # systemd's EnvironmentFile: in double quotes the value is kept as typed,
  # but a backslash and a double quote need a backslash.
  pw="${pw//\\/\\\\}"
  pw="${pw//\"/\\\"}"
  file_text="GAMBIT_SERVER_PASSWORD=\"${pw}\""
  as_root install -d -m 0700 -o root -g root "${PASSWORD_DIR}"
  printf '%s\n' "${file_text}" | as_root install -m 0600 -o root -g root /dev/stdin "${PASSWORD_FILE}"
  say "Saved to ${PASSWORD_FILE} (root only). Restarting the server (a run in progress ends)."
  as_root systemctl restart "${SERVICE_NAME}.service"
  verify_running
  note "Players are asked for the password when they pick Direct."
  note "Tailscale is still the safer way to host: this password is not a substitute for it."
}

do_remove_password() {
  check_platform
  as_root rm -f "${PASSWORD_FILE}"
  say "Password removed. Restarting the server: anyone who can reach it may join."
  as_root systemctl restart "${SERVICE_NAME}.service"
  verify_running
}

do_status() {
  check_platform
  systemctl status "${SERVICE_NAME}.service" --no-pager || true
  [ -r "${INSTALL_DIR}/current/VERSION" ] && echo "Installed commit: $(cat "${INSTALL_DIR}/current/VERSION")"
  if as_root test -e "${PASSWORD_FILE}"; then echo "Password: set (${PASSWORD_FILE})"; else echo "Password: none (anyone who can reach the port may join)"; fi
  print_address
  print_firewall_hint
}

# tools/host/coop.sh sources this file for the functions above.
if [ "${BASH_SOURCE[0]}" != "$0" ]; then return 0; fi

case "${1:-install}" in
  install | --install) do_install ;;
  --uninstall | uninstall) do_uninstall ;;
  --status | status) do_status ;;
  --set-password) do_set_password ;;
  --remove-password) do_remove_password ;;
  -h | --help | help) usage ;;
  *) usage >&2; exit 2 ;;
esac
