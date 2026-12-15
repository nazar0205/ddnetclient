"""Instrument only the Linux test checkout. The Android target never links the fixture."""
from pathlib import Path
import re
import sys

root = Path(sys.argv[1])
previous = Path(sys.argv[2]) / 'avoid/module'

def patch(path, anchor, replacement):
    file = root / path
    text = file.read_text()
    assert text.count(anchor) == 1, (file, anchor)
    file.write_text(text.replace(anchor, replacement))

patch('src/game/collision.h', 'class CCollision\n{', 'class CCollision\n{\n\tfriend class AvoidFixture;')
patch('src/engine/client/client.cpp', 'const int64_t MainStart = time_get();',
      'extern int AvoidBench();\n\tif(argc == 1) return AvoidBench();\n\tconst int64_t MainStart = time_get();')
# Same physics, input trace and toolchain. Namespace the previous planner, with
# the identical integration surface (including the detached world copier).
legacy = (previous / 'avoid_search.h').read_text() + '\n' + (previous / 'avoid.h').read_text().replace('#include "avoid_search.h"', '')
legacy = legacy.replace('#include "ai_budget.h"', '')
legacy = re.sub(r'\bavoid\b', 'legacy', legacy).replace('CAvoid', 'CLegacy')
(root / 'legacy.h').write_text(legacy)
defaults = re.findall(r'MACRO_CONFIG_INT\((ClAvoid\w*), \w+, (\d+),', (root / 'src/engine/shared/config_variables.h').read_text())
assert len(defaults) >= 30
(root / 'defaults.h').write_text(''.join(f'g_Config.m_{name} = {value};\n' for name, value in defaults))
(root / 'bench.cpp').write_text((Path(__file__).parent / 'world.cpp').read_text())
with (root / 'CMakeLists.txt').open('a') as out:
    out.write('\ntarget_sources(game-client PRIVATE bench.cpp)\n')

# Baseline classes are compiled only into the offline benchmark.
for header, cls in [('dummy_ai', 'CDummyAI'), ('air_hold', 'CAirHold')]:
    source = (Path('baseline49/avoid/module') / (header + '.h')).read_text()
    dest = root / 'src/game/client/avoid' / (header + '_49.h')
    dest.write_text(source.replace('class ' + cls, 'class ' + cls + '49'))

# Build 51 is a separate pinned baseline, even when previous is overridden.
source = (Path('baseline51/avoid/module') / 'dummy_ai.h').read_text()
(root / 'src/game/client/avoid/dummy_ai_51.h').write_text(source.replace('class CDummyAI', 'class CDummyAI51', 1))

# Test-only per-controller cap on the real shared ledger. This is not present
# in Android builds; all three historical planners see identical limits.
patch('src/game/client/avoid/ai_budget.h', 'int m_Tick=-1,m_Limit=3400;',
      'int m_Tick=-1,m_Limit=3400;\n\tint m_BenchSlice=1000000;')
patch('src/game/client/avoid/ai_budget.h', 'enum Part { Avoid, Dummy, Hold };',
      'enum Part { Avoid, Dummy, Hold };\n\tvoid SetBenchSlice(int us){m_BenchSlice=us;}')
patch('src/game/client/avoid/ai_budget.h', 'm_pBudget->Available(m_Part));',
      'std::min(m_pBudget->Available(m_Part), m_Part==Dummy?m_pBudget->m_BenchSlice:1000000));')

# Build 66 is pinned and replayed on the same runner. The common freeze
# sampler is identical in both classes; remove only its duplicate definition.
source = (Path('baseline66/avoid/module') / 'dummy_ai.h').read_text()
start = source.index('namespace dummy_ai')
stop = source.index('class CDummyAI', start)
current = (root / 'src/game/client/avoid/dummy_ai.h').read_text()
assert source[start:stop] in current, 'baseline freeze sampler changed'
source = source[:start] + source[stop:]
(root / 'src/game/client/avoid/dummy_ai_66.h').write_text(source.replace('class CDummyAI', 'class CDummyAI66', 1))

patch('src/game/client/avoid/dummy_ai.h','class CDummyAI\n{','class CDummyAI\n{\n\tfriend class AvoidFixture;')

patch('src/game/client/avoid/avoid.h','class CAvoid\n{','class CAvoid\n{\n\tfriend class AvoidFixture;')
