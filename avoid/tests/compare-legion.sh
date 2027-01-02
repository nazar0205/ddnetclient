#!/usr/bin/env bash
# Both controllers run against the same pinned DDNet world and scenarios.
set -euo pipefail
# Pin comparison inputs for both binaries. Additional candidate unit
# checks still run separately in the full native workflow.
python3 avoid/tests/fixture.py upstream previous
root=$PWD
cd upstream
mkdir -p src/generated obj
python3 - <<'PY'
from pathlib import Path
import re, subprocess, sys
for seven,name,arg in re.findall(r'generate_source(7?)\("src/generated/([^"]+)" "([^"]+)"', Path("CMakeLists.txt").read_text()):
    cmd = ["-m","datasrc.seven.compile"] if seven else ["datasrc/compile.py"]
    with open("src/generated/"+name, "w") as out:
        subprocess.run([sys.executable,*cmd,arg],stdout=out,check=True)
PY
cat > main.cpp <<'CPP'
#include <engine/shared/config.h>
CConfig g_Config;
int AvoidBench();
int main(){return AvoidBench();}
CPP
export CXXFLAGS="-std=c++20 -O3 -DNDEBUG -ffunction-sections -fdata-sections -Isrc -I. -DCONF_FAMILY_UNIX -DCONF_PLATFORM_LINUX"
printf '%s\n' main.cpp src/game/client/prediction/{,entities/}*.cpp src/game/{collision,gamecore,mapbugs,mapitems,prng,teamscore}.cpp src/base/{str,mem,dbg,time,log,hash}.cpp src/generated/client_data.cpp |
    xargs -P 4 -n1 bash -ec 'c++ $CXXFLAGS -c "$0" -o obj/$(basename "$0").o'
for version in control candidate; do
    mkdir -p "$version/game/client"
    source="$root/$version"
    if [[ $version == candidate ]]; then source=$root; fi
    cp -R src/game/client/avoid "$version/game/client/"
    cp "$source"/avoid/module/*.h "$version/game/client/avoid/"
    # Match the access grants in fixture.py, including for the control.
    for module in avoid dummy_ai; do
        sed -i '/^class C\(DummyAI\|Avoid\)$/ { n; a\    friend class AvoidFixture;
}' "$version/game/client/avoid/$module.h"
    done
    objects=(obj/*.o)
    c++ -I"$version" $CXXFLAGS bench.cpp "${objects[@]}" -Wl,--gc-sections -o "run-$version"
    env AVOID_LOCAL_TEST=1 LEGION_PARITY=1 "./run-$version" > "$version.motion"
    test -s "$version.motion"
done
cmp control.motion candidate.motion
echo 'MOTION 200000 movements and 20000 tile sweeps match' | tee "$root/candidate-parity.log"
# Rotate which binary runs first. Always run serially so they don't share CPU.
order=(control candidate)
status=0
for offset in 0 1; do
    version=${order[$(((PASS+offset)%2))]}
    echo "RUN $PASS $version"
    for suite in AVOID_VERTICAL_TEST AVOID_LEGION_TEST AVOID_RESCUE_TEST AVOID_TACTICS_TEST AVOID_AWARE_TEST LEGION_LAB5 FULL LEGION_CORE AVOID_VALIDATION_TEST; do
        env AVOID_LOCAL_TEST=1 "$suite=1" stdbuf -oL "./run-$version" 2>&1 | tee "$root/$version-$suite.log" |
            grep -E '^(VERT |LAB5|REACQUIRE|AWARE|CHECK|DISTURB|LONG|TACTIC|RESULT|PERF 2|PRESSURE|PATH|EDGE-|TEAM-LAB|SQUAD|BOT|COST current|SHARED|ASSIST)' || status=1
    done
    env AVOID_LOCAL_TEST=1 STABILITY=1 SAMPLE=40 "./run-$version" | tee "$root/$version-STRESS.log" | grep '^STRESS' || status=1
    for mode in 8 9; do
        env AVOID_LOCAL_TEST=1 STABILITY=1 SAMPLE=100 ONLY="$mode" VARY_IMPACTS=1 "./run-$version" |
            tee "$root/$version-CADENCE-$mode.log" | grep '^STRESS' | sed 's/^STRESS/CADENCE/' || status=1
    done
    env AVOID_LOCAL_TEST=1 LEGION_PROFILE=1 "./run-$version" | tee "$root/$version-OBSIDIAN.log" || status=1
    env AVOID_LOCAL_TEST=1 LEGION_ADVERSE=1 "./run-$version" | tee "$root/$version-ADVERSE.log" || status=1
    env AVOID_LOCAL_TEST=1 LEGION_RESIST=1 "./run-$version" | tee "$root/$version-RESIST.log" || status=1
    for level in 4 5 6; do
        env AVOID_LOCAL_TEST=1 AGG4="$level" TRIALS=40 MULTI=1 "./run-$version" | tee "$root/$version-MULTI-$level.log" || status=1
    done
done
exit "$status"
