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
legacy = re.sub(r'\bavoid\b', 'legacy', legacy).replace('CAvoid', 'CLegacy')
(root / 'legacy.h').write_text(legacy)
defaults = re.findall(r'MACRO_CONFIG_INT\((ClAvoid\w*), \w+, (\d+),', (root / 'src/engine/shared/config_variables.h').read_text())
assert len(defaults) >= 30
(root / 'defaults.h').write_text(''.join(f'g_Config.m_{name} = {value};\n' for name, value in defaults))
(root / 'bench.cpp').write_text((Path(__file__).parent / 'world.cpp').read_text())
(root / 'legion.inc').write_text((Path(__file__).parent / 'legion.inc').read_text())
(root / "validation.inc").write_text((Path(__file__).parent / "validation.inc").read_text())
(root / "awareness.inc").write_text((Path(__file__).parent / "awareness.inc").read_text())
(root / "stability.inc").write_text((Path(__file__).parent / "stability.inc").read_text())
(root / "legion5.inc").write_text((Path(__file__).parent / "legion5.inc").read_text())
(root / "aggressive.inc").write_text((Path(__file__).parent / "aggressive.inc").read_text())
(root / "tactics.inc").write_text((Path(__file__).parent / "tactics.inc").read_text())
with (root / 'CMakeLists.txt').open('a') as out:
    out.write('\ntarget_sources(game-client PRIVATE bench.cpp)\n')

# Baseline classes are compiled only into the offline benchmark.
for header, cls in [('dummy_ai', 'CDummyAI'), ('air_hold', 'CAirHold')]:
    source = (Path('baseline47/avoid/module') / (header + '.h')).read_text()
    dest = root / 'src/game/client/avoid' / (header + '_47.h')
    dest.write_text(source.replace('class ' + cls, 'class ' + cls + '47'))

patch('src/game/client/avoid/avoid.h','class CAvoid\n{','class CAvoid\n{\n\tfriend class AvoidFixture;')
patch('src/game/client/avoid/dummy_ai.h','class CDummyAI\n{','class CDummyAI\n{\n\tfriend class AvoidFixture;')

# The integration driver is absent from the Android build. Only run it
# explicitly on the ephemeral, non-advertised local server in loopback.sh.
# Block background HTTP (master lists, news, updates) before curl queues any
# request. The game sockets still connect to the fixture's loopback address.
http = 'src/engine/shared/http_curl.cpp'
patch(http, '#include <cstring>', '#include <cstdlib>\n#include <cstring>')
patch(http, 'if(m_Shutdown || m_State == CHttpCurl::ERROR)\n\t{\n\t\tstr_copy(pRequestImpl->m_aErr, "Shutting down");',
      'if(const bool LocalTest = std::getenv("AVOID_LOCAL_TEST"); LocalTest || m_Shutdown || m_State == CHttpCurl::ERROR)\n\t{\n\t\tstr_copy(pRequestImpl->m_aErr, LocalTest ? "HTTP disabled for local-only fixture" : "Shutting down");')
loopback = (Path(__file__).parent / 'loopback.inc').read_text()
# Check the shipped client after settings load, independently of the
# generator. Resolve names from the final DDNet config declarations.
profile = (Path(__file__).resolve().parents[1] / 'obsidian_startup.txt').read_text().strip()
keys = dict(part.split('=') for part in profile.split(';')[1:-1])
ids = {key: name for name, key in re.findall(r'MACRO_CONFIG_INT\((ClAvoid\w+), cl_avoid_(\w+),',
       (root / 'src/engine/shared/config_variables.h').read_text())}
assert len(keys) == 93 and keys.keys() <= ids.keys()
# Only the explicit profile suite uses the shipped settings. Keep
# the historical benchmarks on their original controller defaults.
assert all(value.isdigit() for value in keys.values())
(root / 'profile.h').write_text(''.join(f'g_Config.m_{ids[key]} = {value};\n' for key, value in keys.items()))
checks = ['g_Config.m_ClObsidianPresetRevision == 1']
for key, value in keys.items():
    # The controller test changes the FOV to 71 and saves it on exit.
    expected = f'(Reload ? 71 : {value})' if key == 'hook_aim_fov' else value
    checks.append(f'g_Config.m_{ids[key]} == {expected}')
condition = ' &&\n\t\t\t'.join(checks)
loopback = r"""
if(std::getenv("AVOID_LOCAL_TEST"))
{
	static bool CheckedProfile = false;
	if(!CheckedProfile)
	{
		CheckedProfile = true;
		const bool Reload = std::getenv("AVOID_CHECK_RELOAD") != nullptr;
		const bool Matches = @CHECK_PROFILE@;
		log_info("test", "LOOPBACK profile %s %s", Reload ? "restart" : "initial", Matches ? "PASS" : "FAIL");
		if(Reload || !Matches)
		{
			Client()->Quit();
			return;
		}
	}
}
""".replace('@CHECK_PROFILE@', condition) + loopback
patch('src/game/client/gameclient.cpp', '#include "gameclient.h"', '#include "gameclient.h"\n#include <cstdlib>')
patch('src/game/client/gameclient.cpp', 'void CGameClient::OnUpdate()\n{', 'void CGameClient::OnUpdate()\n{\n' + loopback)

# Compare against the exact pre-audit bot and its own selection/scoring helpers.
base = Path('baseline75/avoid/module')
logic = (base / 'dummy_logic.h').read_text().replace('namespace dummy_ai', 'namespace dummy75')
bot = (base / 'dummy_ai.h').read_text().replace('#include "dummy_logic.h"', '')
bot = bot.replace('dummy_ai::', 'dummy75::').replace('class CDummyAI', 'class CDummyAI75')
(root / 'src/game/client/avoid/baseline75.h').write_text(logic + '\n' + bot)
