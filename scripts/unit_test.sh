#!/bin/sh
set -u

BIN="$(pwd)/bin/calboxc"
fail=0
pass=0

check() {
  name="$1"; shift
  if "$BIN" "$@" >/dev/null 2>&1; then
    rc=0
  else
    rc=$?
  fi
  # $expect is set by caller via EXPECT
  if [ "$EXPECT" = "ok" ]; then
    if [ "$rc" -eq 0 ]; then echo "PASS: $name"; pass=$((pass+1)); else echo "FAIL: $name (rc=$rc)"; fail=$((fail+1)); fi
  else
    if [ "$rc" -ne 0 ]; then echo "PASS: $name"; pass=$((pass+1)); else echo "FAIL: $name (expected fail)"; fail=$((fail+1)); fi
  fi
}

# ok cases
EXPECT=ok; check "version" --version
EXPECT=ok; check "help" --help

# reject cases
EXPECT=fail; check "invalid user" --user abc /tmp
EXPECT=fail; check "invalid pids 0" --pids 0 /tmp
EXPECT=fail; check "invalid pids neg" --pids -1 /tmp
EXPECT=fail; check "invalid bridge" --bridge 'bad;name' /tmp
EXPECT=fail; check "invalid publish" --publish abc /tmp
EXPECT=fail; check "invalid dns" --dns not-an-ip /tmp
EXPECT=fail; check "invalid volume" --volume badspec /tmp
EXPECT=fail; check "invalid ip" --ip not-an-ip /tmp
EXPECT=fail; check "invalid port 0" --publish 0:80 /tmp
EXPECT=fail; check "invalid port high" --publish 70000:80 /tmp

echo "unit tests: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
