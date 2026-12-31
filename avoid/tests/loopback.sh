#!/usr/bin/env bash
set -euo pipefail
test_home="$(mktemp -d)"
export HOME="$test_home"
export XDG_DATA_HOME="$HOME/data" XDG_CONFIG_HOME="$HOME/config"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
export AVOID_LOCAL_TEST=1
./DDNet-Server "bindaddr 127.0.0.1" "sv_port 8314" "sv_register 0" "sv_max_clients_per_ip 4" > server.log 2>&1 &
server=$!
cleanup() {
  kill "$server" 2>/dev/null || true
  wait "$server" || true
  rm -rf -- "${test_home:?}"
}
trap cleanup EXIT
sleep 2
if ! kill -0 "$server" 2>/dev/null; then grep -Ei 'error|failed|map|joining|connected|slot|warning|loopback|timeout|network' server.log | grep -Eiv 'key|rcon|password|token' | tail -30; exit 1; fi
if ! timeout 75 ./DDNet "cl_show_welcome 0" "cl_skip_start_menu 1" "cl_download_skins 0" "cl_refresh_rate 100" "snd_enable 0" "player_name tester" "dummy_name partner" "connect 127.0.0.1:8314" >client.log 2>&1 ||
   ! grep -q 'LOOPBACK PASS' client.log; then
  grep -Ei 'error|failed|map|entered|joined|connect|slot|warning|loopback|timeout|network' server.log client.log | grep -Eiv 'key|rcon|password|token' | tail -55 || true
  exit 1
fi
grep 'LOOPBACK ' client.log
grep -q 'LOOPBACK profile initial PASS' client.log

settings="$(find "$HOME" -name settings_ddnet.cfg -print -quit)"
test -n "$settings"
grep -Eq '^cl_legion_distance_2 321' "$settings"
grep -Eq '^cl_avoid_hook_aim_fov 71' "$settings"
if grep -Eq '^cl_(avoid_(dummy_mode|main_mode|dummy_whitelist)|legion_mode_[23]) ' "$settings"; then
  echo 'LOOPBACK FAIL session-only state saved'
  exit 1
fi
echo 'LOOPBACK PASS preferences saved, no session-only modes or whitelist'

# Use the same temporary HOME to verify the persisted marker and the user's
# new FOV. No server connection or second join is needed on this launch.
grep -Eq '^cl_obsidian_preset_revision 1' "$settings"
AVOID_CHECK_RELOAD=1 timeout 45 ./DDNet "cl_show_welcome 0" "snd_enable 0" >profile-restart.log 2>&1
grep 'LOOPBACK profile restart PASS' profile-restart.log
