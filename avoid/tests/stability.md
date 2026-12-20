# Offline stability benchmark

Build a headless client with run-world.sh, then run run-stability.sh with the
path to that executable. The client runs local fixtures without joining a server.
The test logs report freezing or leaving the game layer as a loss. A forced
last tick only exhausts direction, jump and hook with a busy hook and fixed
fire. It does not certify that the preceding trajectory was unavoidable.

For paired comparisons, compile the same test sources and fixture extensions
against each controller revision. Use the same PASS and SAMPLE for both.
The default is PASS=1 and SAMPLE=1000. Additional short validation sets use
PASS values 17, 42, 73, 107 and 128 with SAMPLE=200 each. For example

    AVOID_LOCAL_TEST=1 STABILITY=1 PASS=17 SAMPLE=200 ./native/DDNet

ONLY selects one zero-based series. EXHAUSTED=1 ONLY=12 stresses flights
with spent jumps. ENDURANCE=1 runs one million ticks of the main character,
with cumulative counters at 10k, 100k and 1M. Unset these flags to disable them.
A lost character respawns. Timings are elapsed controller time on the host,
not device CPU utilization. Compare the same host class and retain raw logs.
