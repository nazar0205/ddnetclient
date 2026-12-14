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
 int profile = (g_TestPolicy-1)%6;
 options.anchorWeight = 1000;
 options.directionWeight = 250;
 const int toward = delta.x > 0 ? -1 : 1;
 options.exitDir = -options.exitDir;
 if(local->IsGrounded() && !ctx.impact)
    options.exitDir = profile%3 == 0 ? 0 : profile%3==1 ? toward : -toward;
 else if(profile>=3) options.exitDir=toward;
}
''')
patch('src/game/client/avoid/avoid.h', 'us/6)), cause);', '''us/6)), cause);
if(g_TestPolicy>0 && options.combo && options.count && k->m_HookState == HOOK_IDLE){
 const int toward = k->m_Pos.x < source.GetCharacterById(ctx.hammer)->Core()->m_Pos.x ? 1 : -1;
 const int angle = (g_TestPolicy-1)/6 - 10;
 const float rad = 0.08726646f * angle;
 options.anchors[0].x = toward*(int)std::lround(400*std::sin(rad));
 options.anchors[0].y = (int)std::lround(400*std::cos(rad));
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
