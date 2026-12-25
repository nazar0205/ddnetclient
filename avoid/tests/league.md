# Offline Legion league

From the repository root, prepare the same detached physics bench as the
paired GitHub workflow (including its control and historical fixture folders).
Use a clone containing both 6a34671 and 7f3fe80. The script only reads local
Git objects. It uses the generated headers and native objects left in upstream
by compare-legion.sh. Rebuild in a fresh directory after changing the physics
or compiler.

```sh
bash avoid/tests/build-league.sh
python3 avoid/tests/train_league.py upstream/run-league --size 48 --seed 995071 --out league-run
python3 avoid/tests/check_league.py upstream/run-league --mask 10 --out release.log
echo '22005 10 123 0' | LEAGUE_TRACE=1 upstream/run-league
```

Each input row contains seed, strategy mask, opposing revision and candidate
side. Replay rows are also stored in incidents.jsonl. Supply LEAGUE_EXTRA=1
to reproduce a release-check map. Timed planning may change decisions between
runs. DUEL rows contain these four fields followed by layout, outcome, longest
idle streak, attached ticks, checked character states and per-bot budget in µs.
A loss includes simultaneous freezes. A win requires a frozen opponent and
an unfrozen actor. Draws last 90 ticks. Neither controller sees the future
commands or the random generator. Both issue inputs before the world advances.
Two sides exchange spawn positions and direct-input priority on each map.

The search tests approach/release (1), backstep/re-entry (2), immediate
hammer response (4) and roof spacing (8). Zero disables these tactics in
the new architecture. It is not the previous build. Mask 16 in check_league
uses the actual Build 123 controller. Opponents 122 and 123 are built in
separate translation units against common DDNet physics. The mirror world
receives the same commands and checks for accumulating divergence from the
main prediction world. It is not a server simulation.

Selection uses a discrete population, replays losses, mutates one bit,
combines tactics and freezes a winner before the holdout. The report is
advisory. Client binaries use a compile-time selection only. An independent
release check uses three more layout families and the two pinned opponents.
Neither the trainer nor the opponent builds are linked into Android.
