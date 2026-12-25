#!/usr/bin/env bash
# Run after compare-legion.sh, from repository root. No network or Android dependencies.
set -euo pipefail
root=$PWD
cd upstream
flags=(-std=c++20 -O3 -DNDEBUG -ffunction-sections -fdata-sections -Isrc -I. -DCONF_FAMILY_UNIX -DCONF_PLATFORM_LINUX)
pids=()
for pair in 122:6a3467142b09aeea0dd3da04114f429823214be6 123:7f3fe80eddca40709ac645847555b740e6a7aeb8; do
    rev=${pair%:*}
    dir=league-$rev/game/client/avoid
    mkdir -p "$dir"
    git -C "$root" archive "${pair#*:}" avoid/module | tar -x --strip-components=2 -C "$dir"
    if [[ ! -s peer-$rev.o || "$root/avoid/tests/league_peer.cpp" -nt peer-$rev.o ]]; then
        c++ -I"league-$rev" "${flags[@]}" -DLEAGUE_REV="$rev" -c "$root/avoid/tests/league_peer.cpp" -o "peer-$rev.o" &
        pids+=("$!")
    fi
done
for pid in "${pids[@]}"; do wait "$pid"; done
if [[ ${1:-} == peers ]]; then test -s peer-122.o && test -s peer-123.o; exit; fi
mkdir -p league/game/client/avoid
cp -R src/game/client/avoid/. league/game/client/avoid/
cp "$root"/avoid/module/*.h league/game/client/avoid/
sed -i '/^class C\(DummyAI\|Avoid\)$/ { n; a\    friend class AvoidFixture;
}' league/game/client/avoid/{avoid,dummy_ai}.h
sed '/^static void CheckSwitchFreezeHorizon()/,$d' bench.cpp > league.cpp
cat "$root/avoid/tests/league.inc" >> league.cpp
c++ -Ileague "${flags[@]}" -DLEGION_LEAGUE league.cpp obj/*.o peer-{122,123}.o -Wl,--gc-sections -o run-league
