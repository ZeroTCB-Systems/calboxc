#!/bin/sh
set -u

ROOTFS="${ROOTFS:-$HOME/scratchpad/rootfs}"
BIN="$(pwd)/bin/calboxc"
fail=0
pass=0

# ensure rootfs exists
if [ ! -d "$ROOTFS" ]; then
  mkdir -p "$ROOTFS"
fi

run() {
  "$BIN" --userns "$ROOTFS" -- /bin/sh -c "$1" 2>&1
}

# read-only rootfs
if run 'echo x > /hello' | grep -q "Read-only file system"; then
  echo "PASS: read-only rootfs"; pass=$((pass+1))
else
  echo "FAIL: read-only rootfs"; fail=$((fail+1))
fi

# seccomp blocks mount
if run 'mount -t tmpfs none /tmp 2>&1' | grep -qi "permission denied\|not permitted"; then
  echo "PASS: mount blocked"; pass=$((pass+1))
else
  echo "FAIL: mount blocked"; fail=$((fail+1))
fi

# capability drop
if run 'grep CapEff /proc/self/status' | grep -q '0000000000000000'; then
  echo "PASS: caps dropped"; pass=$((pass+1))
else
  echo "FAIL: caps dropped"; fail=$((fail+1))
fi

# shell injection rejected
if "$BIN" --userns --bridge 'br0;echo INJECTED' "$ROOTFS" -- /bin/true 2>&1 | grep -q INJECTED; then
  echo "FAIL: injection"; fail=$((fail+1))
else
  echo "PASS: injection blocked"; pass=$((pass+1))
fi

echo "security tests: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
