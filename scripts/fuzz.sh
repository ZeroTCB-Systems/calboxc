#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
./scripts/fuzz_test.sh | tee test/results/fuzz.txt
