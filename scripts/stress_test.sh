#!/bin/bash
set -uo pipefail
ROOTFS="${ROOTFS:-$HOME/scratchpad/rootfs}"
BIN="${BIN:-./bin/calboxc}"
N="${1:-20}"
FAIL=0
for i in $(seq 1 "$N"); do
  $BIN --userns -w "$ROOTFS" -- /bin/echo "stress $i" >/dev/null 2>&1 || FAIL=$((FAIL+1))
done
echo "stress: $N runs, $FAIL failures"
exit $FAIL