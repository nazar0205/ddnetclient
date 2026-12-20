#!/usr/bin/env bash
# Run identical offline fixtures on two binaries, alternating which runs first.
set -euo pipefail
control=${1:?provide the control executable}
candidate=${2:?provide the candidate executable}
export AVOID_LOCAL_TEST=1 STABILITY=1 SAMPLE=200
unset ONLY ENDURANCE EXHAUSTED TRACE_FLIGHT AVOID_PROFILE
for seed in 17 42 73 107 128; do
    order=(control candidate)
    if ((seed % 2 == 0)); then order=(candidate control); fi
    for side in "${order[@]}"; do
        PASS=$seed "${!side}" | tee "check-$seed-$side.log"
    done
done
