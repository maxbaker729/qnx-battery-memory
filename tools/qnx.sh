#!/usr/bin/env bash
# Build for QNX and run on the QNX 8.0 guest in QEMU, from the Mac.
#
#   tools/qnx.sh up                 boot the QNX guest (QEMU, TCG)
#   tools/qnx.sh down               stop it
#   tools/qnx.sh build              make qnx, inside the qnx-build container
#   tools/qnx.sh run BIN [ARGS...]  copy BIN to the guest's /tmp and run it
#   tools/qnx.sh sh 'CMD'           run a shell command on the guest
#   tools/qnx.sh push FILE...       copy files to the guest's /tmp/bm
#
# The QEMU setup comes from github.com/evaaliya/qnx-macos-qemu (Apache-2.0),
# cloned at ~/qnx-macos-qemu. The SSH key is a dedicated local-only key.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QEMU_KIT="${QEMU_KIT:-$HOME/qnx-macos-qemu}"
export QNX_SSH_KEY="${QNX_SSH_KEY:-$HOME/.ssh/qnx_qemu_ed25519}"
export PATH="$HOME/.docker/bin:/usr/local/bin:$PATH"
PORT="${QNX_SSH_PORT:-2222}"
KNOWN="$HOME/qnxprojects/targets/qemu-qnx800-aarch64le/known_hosts"
SSH_OPTS=(-q -o StrictHostKeyChecking=accept-new -o UserKnownHostsFile="$KNOWN" -P "$PORT" -i "$QNX_SSH_KEY")

die() { echo "error: $*" >&2; exit 1; }

case "${1:-}" in
  up)   "$QEMU_KIT/scripts/up.sh" ;;
  down) "$QEMU_KIT/scripts/down.sh" ;;
  build)
    rel="${ROOT#"$HOME"/}"
    [[ "$rel" != "$ROOT" ]] || die "project must live under \$HOME so the container can see it"
    docker exec -i qnx-build bash -s -- "$rel" <<'EOS'
set -eo pipefail
source /usr/local/qnx/env/bin/activate
source "$HOME/qnx800/qnxsdp-env.sh" >/dev/null
cd "$HOME/$1"
make qnx
EOS
    ;;
  run)
    bin="${2:-}"; [[ -f "$bin" ]] || die "no such binary: $bin"
    shift 2
    scp "${SSH_OPTS[@]}" "$bin" "root@localhost:/tmp/$(basename "$bin")"
    ssh "${SSH_OPTS[@]/-P/-p}" root@localhost "/tmp/$(basename "$bin")" "$@"
    ;;
  push)
    shift
    ssh "${SSH_OPTS[@]/-P/-p}" root@localhost "mkdir -p /tmp/bm"
    scp "${SSH_OPTS[@]}" "$@" root@localhost:/tmp/bm/
    ;;
  sh)
    shift
    ssh "${SSH_OPTS[@]/-P/-p}" root@localhost "$@"
    ;;
  *) sed -n '2,10p' "$0"; exit 2 ;;
esac
