#!/bin/sh
set -eu

PREFIX="${PREFIX:-/usr/local}"

if [ ! -x bin/calboxc ]; then
  echo "building calboxc..."
  make
fi

install -d "$PREFIX/bin" "$PREFIX/share/man/man1" "$PREFIX/share/doc/calboxc"

install -m 0755 bin/calboxc "$PREFIX/bin/calboxc"
install -m 0644 docs/calboxc.1 "$PREFIX/share/man/man1/calboxc.1"

for f in docs/*; do
  if [ -f "$f" ]; then
    install -m 0644 "$f" "$PREFIX/share/doc/calboxc/$(basename "$f")"
  fi
done

echo "installed calboxc to $PREFIX/bin/calboxc"
echo "installed man page to $PREFIX/share/man/man1/calboxc.1"
echo "installed docs to $PREFIX/share/doc/calboxc"
echo "version: $(./bin/calboxc --version)"
