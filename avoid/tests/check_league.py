"""Fresh release check, with two pinned opponents and new map families."""
import argparse
import collections
import os
from pathlib import Path
import random
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('binary', type=Path)
parser.add_argument('--mask', type=int, default=10, choices=range(16))
parser.add_argument('--out', type=Path, default=Path('release.log'))
args = parser.parse_args()
rng = random.Random(529311)
cases = [(seed, mask, rev, side) for seed in rng.sample(range(500000, 900000), 80)
         for rev in (122, 123) for side in range(2) for mask in (16, args.mask)]
rng.shuffle(cases)
raw = subprocess.check_output([args.binary.resolve()], text=True,
                              input=''.join('%d %d %d %d\n' % job for job in cases),
                              env=dict(PATH=os.environ['PATH'], LEAGUE_EXTRA='1'), timeout=1800)
rows = raw.splitlines()
if len(rows) != len(cases):
    raise RuntimeError('missing results')
score = collections.defaultdict(collections.Counter)
for job, line in zip(cases, rows):
    label, *values = line.split()
    seed, mask, rev, side, layout, outcome, idle, hooks, checked, budget = map(int, values)
    if label != 'DUEL' or job != (seed, mask, rev, side) or not checked:
        raise RuntimeError('invalid match')
    for key in [(mask, rev), (mask, 'all')]:
        score[key][{-1:'losses', 1:'wins', 0:'draws'}[outcome]] += 1
        score[key]['checked'] += checked
        score[key]['stalls'] += idle >= 15
args.out.write_text(raw)
for k, v in score.items():
    print(k, dict(v))
