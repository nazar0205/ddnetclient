#!/usr/bin/env bash
set -euo pipefail
test_home="$(mktemp -d)"
export HOME="$test_home"
export XDG_DATA_HOME="$HOME/data" XDG_CONFIG_HOME="$HOME/config"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
./DDNet-Server "bindaddr 127.0.0.1" "sv_port 8314" "sv_register 0" "sv_max_clients_per_ip 4" > server.log 2>&1 &
server=$!
cleanup() {
  kill "$server" 2>/dev/null || true
  wait "$server" || true
  rm -rf -- "${test_home:?}"
}
trap cleanup EXIT
sleep 2
if ! kill -0 "$server" 2>/dev/null; then tail -30 server.log; exit 1; fi
if ! AVOID_LOCAL_TEST=1 timeout 75 ./DDNet "cl_show_welcome 0" "cl_skip_start_menu 1" "cl_download_skins 0" "cl_refresh_rate 100" "snd_enable 0" "player_name tester" "dummy_name partner" "connect 127.0.0.1:8314" >client.log 2>&1 ||
   ! grep -q 'LOOPBACK PASS' client.log; then
  tail -40 server.log
  tail -60 client.log
  exit 1
fi
grep 'LOOPBACK ' client.log
