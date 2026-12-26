#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
./scripts/unit_test.sh | tee test/results/unit.txt
