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
patch('src/game/client/avoid/avoid.h', 'class CAvoid\n{', 'inline int g_TestPolicy = 0;\nclass CAvoid\n{')
patch('src/game/client/avoid/avoid.h', 'options.directionWeight = 250;', '''options.directionWeight = 250;
if(g_TestPolicy){
 int mode=(g_TestPolicy-1)%5;
 if(mode==1)options.directionWeight=150;
 if(mode==2)options.directionWeight=350;
 if(mode==3 && k->m_Vel.y>0.5f)options.exitDir=-incoming;
 if(mode==4 && k->m_Vel.y>0.5f)options.exitDir=0;
}''')
patch('src/game/client/avoid/avoid.h','const vec2 dir(0.34202014f*side, 0.93969262f);','''const float rad=(g_TestPolicy?12+(g_TestPolicy-1)/5:20)*0.01745329252f;
 const vec2 dir(side*std::sin(rad), std::cos(rad));''')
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
