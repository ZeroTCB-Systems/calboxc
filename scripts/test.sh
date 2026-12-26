#!/bin/sh
set -eu

IMAGE="${IMAGE:-debian}"
ROOTFS="${ROOTFS:-$HOME/scratchpad/rootfs}"

podman run --rm --privileged \
  -v "$(pwd):/calbox" \
  -v "$ROOTFS:/rootfs:ro" \
  "$IMAGE" /calbox/bin/calboxc --userns /rootfs -- /bin/echo OK
echo "basic: OK"
