#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
./bin/calboxc --version | tee test/results/lean.txt
./bin/calboxc --help >/dev/null 2>&1 && echo "lean: help ok" | tee -a test/results/lean.txt
