#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
./scripts/security_test.sh | tee test/results/security.txt
