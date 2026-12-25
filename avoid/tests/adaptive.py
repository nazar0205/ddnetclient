"""Offline-only bounded parameter search and incident replay for compare-legion binaries."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('binary', type=Path)
parser.add_argument('--samples', type=int, default=80)
parser.add_argument('--out', type=Path, default=Path('training'))
parser.add_argument('--replay', type=Path, help='incident JSON from a previous run')
args = parser.parse_args()
if not 1 <= args.samples <= 1000:
    parser.error('choose 1 to 1000 samples')
args.out.mkdir(parents=True, exist_ok=True)


def run(seed, lead, **options):
    env = dict(PATH=os.environ['PATH'], AVOID_LOCAL_TEST='1', PASS=str(seed),
               LEGION_PROBE_LEAD=str(lead), **{k: str(v) for k, v in options.items()})
    return subprocess.check_output([args.binary.resolve()], env=env, text=True, timeout=240)


if args.replay:
    event = json.loads(args.replay.read_text())
    # Preserve all earlier random draws. CPU deadlines can still change decisions.
    print(run(event['seed'], event['lead'], ONLY=event['mode'], STABILITY=1,
              SAMPLE=event['trial'] + 1, TRACE_FLIGHT=event['trial']))
    raise SystemExit


def evaluate(seed, lead, modes):
    losses = {}
    for mode in modes:
        log = run(seed, lead, STABILITY=1, ONLY=mode, SAMPLE=args.samples)
        key = f'{seed}-{lead}-{mode}'
        (args.out / f'{key}.log').write_text(log)
        match = re.search(r'^STRESS (\w+) n=(\d+) lost=(\d+) .* errors=(\d+)', log, re.M)
        if not match or int(match[2]) != args.samples:
            raise RuntimeError('missing or incomplete replay ' + key)
        losses[match[1]] = int(match[3])
        for line in log.splitlines():
            if line.startswith('FINAL '):
                trial = int(re.search(r'trial=(\d+)', line)[1])
                reason = line.split()[1]
            elif line.startswith('MISMATCH '):
                trial, reason = int(line.split()[2]), 'prediction'
            else:
                continue
            incident = dict(seed=seed, lead=lead, mode=mode, trial=trial, reason=reason, detail=line)
            (args.out / f'{key}-{trial}-{reason}.json').write_text(json.dumps(incident))
        if int(match[4]):
            raise RuntimeError('prediction divergence ' + key)
    print(seed, lead, losses, flush=True)
    return losses


# Only expand the search after an observed failure. Prefer unchanged settings
# on ties. Freeze the winner before touching the unseen maps and seeds.
train = evaluate(37, 4, [8, 9])
scores = {4: sum(train.values())}
if scores[4]:
    for lead in (2, 6, 8):
        scores[lead] = sum(evaluate(37, lead, [8, 9]).values())
winner = min(scores, key=scores.get)
accepted = winner != 4
for seed in (83, 131):
    baseline = evaluate(seed, 4, [7, 8, 9, 10, 12])
    if winner == 4:
        continue
    test = evaluate(seed, winner, [7, 8, 9, 10, 12])
    accepted &= all(test[k] <= baseline[k] for k in baseline) and sum(test.values()) < sum(baseline.values())
summary = dict(training=scores, winner=winner, recommended=winner if accepted else 4)
(args.out / 'summary.json').write_text(json.dumps(summary, indent=2))
print(summary)
