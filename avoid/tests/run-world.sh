#!/usr/bin/env bash
set -euo pipefail
python3 avoid/tests/fixture.py upstream previous
cmake -S upstream -B native -G Ninja -DCMAKE_BUILD_TYPE=Release -DIPO=OFF -DHEADLESS_CLIENT=ON -DVULKAN=OFF -DVIDEORECORDER=OFF -DSERVER=OFF -DDOWNLOAD_GTEST=OFF
cmake --build native --target game-client --parallel 4
cd native
/usr/bin/time -v ./DDNet | tee ../results.txt
