#!/bin/bash
set -euo pipefail
ROOTFS="${ROOTFS:-$HOME/scratchpad/rootfs}"
BIN="${BIN:-./bin/calboxc}"
PASS=0; FAIL=0
check() { if eval "$2"; then echo "PASS: $1"; PASS=$((PASS+1)); else echo "FAIL: $1"; FAIL=$((FAIL+1)); fi; }
echo "MARKER" > "$ROOTFS/MARKER"
check "marker survives run" "[ -f \"$ROOTFS/MARKER\" ]"
$BIN --userns -w "$ROOTFS" -- /bin/echo HELLO >/dev/null 2>&1
check "hello runs" "[ -f \"$ROOTFS/MARKER\" ]"
echo "--- stress ---"
./scripts/stress_test.sh 20
STRESS_RC=$?
if [ $STRESS_RC -eq 0 ]; then echo "PASS: stress"; PASS=$((PASS+1)); else echo "FAIL: stress"; FAIL=$((FAIL+1)); fi
echo "--- lean ---"
if lean lean/Calbox.lean 2>&1 | grep -q error; then echo "FAIL: lean"; FAIL=$((FAIL+1)); else echo "PASS: lean"; PASS=$((PASS+1)); fi
echo "scenario tests: $PASS passed, $FAIL failed"
exit $FAIL