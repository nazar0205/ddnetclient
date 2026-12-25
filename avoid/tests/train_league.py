"""Offline population search. Accept a challenger only on a fresh opponent and maps."""
import argparse
import json
from pathlib import Path
import random
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('binary', type=Path)
parser.add_argument('--out', type=Path, default=Path('league-results'))
parser.add_argument('--size', type=int, default=24)
parser.add_argument('--seed', type=int, default=75141)
args = parser.parse_args()
if not 8 <= args.size <= 1000:
    parser.error('expected 8 to 1000 pairs per round')
args.out.mkdir(parents=True, exist_ok=False)
rng = random.Random(args.seed)
train, fresh, test = [rng.sample(range(i, i + 100000), n)
                      for i, n in [(1, args.size), (100001, args.size), (200001, args.size * 2)]]
# Layout IDs and evaluation outcomes are never passed to either controller.
def round_robin(name, masks, seeds, rev):
    jobs = [(s, m, rev, side) for s in seeds for m in sorted(set(masks)) for side in range(2)]
    rng.shuffle(jobs)
    data = ''.join('%d %d %d %d\n' % job for job in jobs)
    raw = subprocess.check_output([args.binary.resolve()], input=data, text=True, timeout=3600)
    (args.out / (name + '.log')).write_text(raw)
    lines = raw.splitlines()
    if len(lines) != len(jobs):
        raise RuntimeError('missing duel results')
    stats = {}
    failures = set()
    for job, line in zip(jobs, lines):
        label, *row = line.split()
        s, m, peer, side, layout, outcome, idle, hooks, checked, budget = map(int, row)
        if label != 'DUEL' or job != (s, m, peer, side) or not checked:
            raise RuntimeError('bad result')
        a = stats.setdefault(m, dict(wins=0, losses=0, draws=0, stalls=0, checked=0))
        a[{-1:'losses', 1:'wins', 0:'draws'}[outcome]] += 1
        a['stalls'] += idle >= 15
        a['checked'] += checked
        if outcome < 0 or idle >= 15:
            if m == 0:
                failures.add(s)
            with (args.out / 'incidents.jsonl').open('a') as log:
                print(json.dumps(dict(stage=name, replay=job, layout=layout, idle=idle,
                                      outcome=outcome, budget=budget, hook_ticks=hooks)), file=log)
    print(name, stats, flush=True)
    return stats, sorted(failures)


def rank(a):
    # Penalize deaths before rewarding extra contacts. Simultaneous freezes
    # are losses for the evaluated controller, never wins.
    return a['wins'] - a['losses'], -a['losses'], -a['stalls']


qual, hard = round_robin('parents', [0, 1, 2, 4, 8], train, 123)
best = max([1, 2, 4, 8], key=lambda m: rank(qual[m]))
# Single-bit mutations and crossover. Replay difficult positions alongside
# new worlds, then freeze one choice before opening the final split.
variants = [0, best, 15] + [best | bit for bit in (1, 2, 4, 8)]
league, _ = round_robin('offspring', variants, fresh + hard[:args.size//2], 123)
winner = max(sorted(league), key=lambda m: rank(league[m]))
hold, _ = round_robin('holdout', [0, winner], test, 122)
base, challenger = hold[0], hold[winner]
accepted = (rank(challenger) > rank(base) and challenger['losses'] <= base['losses']
            and challenger['wins'] >= base['wins'] and challenger['stalls'] <= base['stalls'])
report = dict(seed=args.seed, size=args.size, replayed=hard[:args.size//2],
              parents=qual, offspring=league, holdout=hold, winner=winner,
              recommended=winner if accepted else 0)
(args.out / 'report.json').write_text(json.dumps(report, indent=2))
print('recommended', report['recommended'])
