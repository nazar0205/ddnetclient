#!/usr/bin/env bash
set -euo pipefail
python3 avoid/tests/fixture.py upstream previous
cmake -S upstream -B native -G Ninja -DCMAKE_BUILD_TYPE=Release -DIPO=OFF -DHEADLESS_CLIENT=ON -DVULKAN=OFF -DVIDEORECORDER=OFF -DSERVER=ON -DDOWNLOAD_GTEST=OFF
cmake --build native --target game-client game-server --parallel 4
cd native
status=0
bash ../avoid/tests/loopback.sh | tee ../results.txt || status=$?
export AVOID_LOCAL_TEST=1
LEGION_AUDIT=1 ./DDNet | tee -a ../results.txt
AVOID_VERTICAL_TEST=1 ./DDNet | tee -a ../results.txt
LEGION_LAB5=1 ./DDNet | tee -a ../results.txt
AVOID_LEGION_TEST=1 ./DDNet | tee -a ../results.txt
AVOID_RESCUE_TEST=1 ./DDNet | tee -a ../results.txt
AVOID_TACTICS_TEST=1 ./DDNet | tee -a ../results.txt
AVOID_AWARE_TEST=1 ./DDNet | tee -a ../results.txt
if [[ -x /usr/bin/time ]]; then
  /usr/bin/time -v ./DDNet | tee -a ../results.txt
else
  time ./DDNet | tee -a ../results.txt
fi
exit "$status"
