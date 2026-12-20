#!/usr/bin/env bash
# Use a headless client built by run-world.sh. No server or network needed.
set -euo pipefail
export AVOID_LOCAL_TEST=1 STABILITY=1
exe="${1:-./native/DDNet}"
"$exe" | tee stress.log
EXHAUSTED=1 ONLY=12 "$exe" | tee exhausted.log
ENDURANCE=1 "$exe" | tee endurance.log
