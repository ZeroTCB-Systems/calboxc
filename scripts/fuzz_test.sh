#!/bin/sh
set -u
BIN="$(pwd)/bin/calboxc"
i=0
crash=0
total=200
while [ $i -lt $total ]; do
  arg=$(tr -dc 'a-zA-Z0-9 _/' </dev/urandom | head -c 32)
  "$BIN" $arg >/dev/null 2>&1
  rc=$?
  if [ "$rc" -eq 139 ] || [ "$rc" -eq 134 ] || [ "$rc" -eq 136 ]; then
    crash=$((crash+1))
    echo "CRASH: rc=$rc arg='$arg'"
  fi
  i=$((i+1))
done
echo "fuzz: $total inputs, $crash crashes"
[ "$crash" -eq 0 ]
