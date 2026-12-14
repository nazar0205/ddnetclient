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
# Test-only sweep of anchor continuity and lateral movement costs.
patch('src/game/client/avoid/avoid.h', 'class CAvoid\n{', 'inline int g_TestPolicy = 0;\nclass CAvoid\n{')
patch('src/game/client/avoid/avoid.h', 'options.directionWeight = 40;', '''
options.directionWeight = 40;
if(g_TestPolicy > 0) {
 int style = (g_TestPolicy-1)%6;
 int approach = (g_TestPolicy-1)/6;
 options.anchorWeight = 1000;
 options.directionWeight = 250;
 options.exitDir = -options.exitDir;
 const int toward = delta.x > 0 ? -1 : 1;
 const bool still = local->IsGrounded() && !ctx.impact;
 if(still){
   if(style==0)options.exitDir=0;
   if(style==1)options.exitDir=toward;
   if(style==2)options.exitDir=-toward;
   if(style==3)options.exitDir=0;
   if(style==4)options.exitDir=toward;
   if(style==5)options.exitDir=-toward;
   if(style>=3)options.directionWeight=1800;
 }
 if(approach==1 && !still) options.exitDir=toward;
 if(approach==2 && !still) options.exitDir=-toward;
 if(approach==3 && !still) options.exitDir=0;
 if(approach==4 && !still) options.directionWeight=1500;
 if(approach==5 && !still) options.directionWeight=0;
 if(approach==6 && !still) options.exitDir=-options.exitDir;
 if(approach==7 && !still) options.directionWeight=400;
 if(approach==8 && !still) options.directionWeight=600;
 if(approach==9 && !still) options.directionWeight=150;
}
''')
# Same physics, input trace and toolchain. Namespace the previous planner, with
# the identical integration surface (including the detached world copier).
legacy = (previous / 'avoid_search.h').read_text() + '\n' + (previous / 'avoid.h').read_text().replace('#include "avoid_search.h"', '')
legacy = re.sub(r'\bavoid\b', 'legacy', legacy).replace('CAvoid', 'CLegacy')
(root / 'legacy.h').write_text(legacy)
defaults = re.findall(r'MACRO_CONFIG_INT\((ClAvoid\w*), \w+, (\d+),', (root / 'src/engine/shared/config_variables.h').read_text())
assert len(defaults) >= 30
(root / 'defaults.h').write_text(''.join(f'g_Config.m_{name} = {value};\n' for name, value in defaults))
(root / 'bench.cpp').write_text((Path(__file__).parent / 'world.cpp').read_text())
with (root / 'CMakeLists.txt').open('a') as out:
    out.write('\ntarget_sources(game-client PRIVATE bench.cpp)\n')
