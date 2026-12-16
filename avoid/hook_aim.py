"""Install the optional manual-hook aim assist."""
def install(replace):
    ch = 'src/game/client/components/controls.h'
    replace(ch, '#include <game/client/avoid/hammer.h>', '#include <game/client/avoid/hammer.h>\n#include <game/client/avoid/hook_aim.h>')
    replace(ch, '\tCAutoHammer m_aAutoHammer[NUM_DUMMIES]{};', '\tCAutoHammer m_aAutoHammer[NUM_DUMMIES]{};\n\tCHookAim m_aHookAim[NUM_DUMMIES]{};')
    cc = 'src/game/client/components/controls.cpp'
    anchor = '\tif(g_Config.m_ClAvoid && Playing)'
    replace(cc, anchor, '''	// Simulate the assisted launch, never redirect an Avoid correction afterwards.
	const bool Aim = m_aHookAim[Dummy].Apply(GameClient()->m_PredictedWorld,
		GameClient()->m_Snap.m_LocalClientId, EffectiveInput,
		Playing && g_Config.m_ClAvoidHookAim && !ManualWeapon &&
		!(EffectiveInput.m_Fire & 1), m_aInputData[Dummy].m_Hook != 0);
''' + anchor)
    anchor = '\tconst bool Hammer = m_aAutoHammer[Dummy].Apply'
    replace(cc, anchor, '\tApplied = Applied || Aim;\n'+anchor)
    replace(cc, 'for(auto &Hammer : m_aAutoHammer) Hammer.Reset();', 'for(auto &Hammer : m_aAutoHammer) Hammer.Reset();\n\tfor(auto &Aim : m_aHookAim) Aim.Reset();')
    replace(cc, 'm_aAutoHammer[g_Config.m_ClDummy].Reset();', 'm_aAutoHammer[g_Config.m_ClDummy].Reset();\n\tm_aHookAim[g_Config.m_ClDummy].Reset();')
    gc = 'src/game/client/gameclient.cpp'
    replace(gc, 'm_Controls.m_aAutoHammer[1].Reset();', 'm_Controls.m_aAutoHammer[1].Reset();\n\tm_Controls.m_aHookAim[1].Reset();')
    players = 'src/game/client/components/players.cpp'
    anchor = '\t\tGameClient()->m_Controls.m_Avoid.Render(Graphics());'
    replace(players, anchor, anchor + '''
	if(Client()->State() == IClient::STATE_ONLINE && !GameClient()->m_Snap.m_SpecInfo.m_Active)
		CHookAim::Render(Graphics(), GameClient()->m_PredictedWorld, GameClient()->m_LegionView>=2 ? Client()->LegionId(GameClient()->m_LegionView) : GameClient()->m_Snap.m_LocalClientId,
			GameClient()->m_Controls.m_aMousePos[g_Config.m_ClDummy]);''')
