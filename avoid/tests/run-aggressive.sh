#!/usr/bin/env bash
# Use the instrumented Linux executable(s) from compare-legion.sh.
# For the control checkout use 07a60ae9fdc7e2e5c06e63cbdf98c0ac68de126b.
set -euo pipefail
export AVOID_LOCAL_TEST=1
unset MULTI
cd "${1:-upstream}"
for scenario in {0..6}; do
    for version in control candidate; do
        echo "RUN $version"
        AGG4=$scenario "./run-$version"
    done
    if ((scenario>=4)); then
        echo "RUN candidate with Multi-Threat"
        AGG4=$scenario MULTI=1 ./run-candidate
    fi
done
