#!/usr/bin/env bash
set -euo pipefail
python3 avoid/tests/fixture.py upstream previous
cmake -S upstream -B native -G Ninja -DCMAKE_BUILD_TYPE=Release -DIPO=OFF -DHEADLESS_CLIENT=ON -DVULKAN=OFF -DVIDEORECORDER=OFF -DSERVER=ON -DDOWNLOAD_GTEST=OFF
cmake --build native --target game-client game-server --parallel 4
cd native
status=0
bash ../avoid/tests/loopback.sh | tee ../results.txt || status=$?
/usr/bin/time -v ./DDNet | tee -a ../results.txt
exit "$status"
