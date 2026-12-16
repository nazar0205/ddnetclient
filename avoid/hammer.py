"""Install the optional hammer input aid after the Avoid source patches."""
def install(replace):
    ch = 'src/game/client/components/controls.h'
    replace(ch, '#include <game/client/avoid/avoid.h>', '#include <game/client/avoid/avoid.h>\n#include <game/client/avoid/hammer.h>')
    replace(ch, '\tCAvoid m_Avoid;', '\tCAvoid m_Avoid;\n\tCAutoHammer m_aAutoHammer[NUM_DUMMIES]{};')
    character = 'src/game/client/prediction/entities/character.h'
    anchor = 'int AvoidFire() const { return m_LatestInput.m_Fire; }'
    replace(character, anchor, anchor + '''
	bool AvoidHammerReady() const
	{
		return m_Core.m_ActiveWeapon == WEAPON_HAMMER && m_ReloadTimer == 0 &&
			(m_QueuedWeapon == -1 || m_QueuedWeapon == WEAPON_HAMMER) &&
			m_Core.m_aWeapons[WEAPON_HAMMER].m_Ammo != 0;
	}''')
    cc = 'src/game/client/components/controls.cpp'
    replace(cc, 'if(g_Config.m_ClAvoid && !g_Config.m_DbgStress &&', 'const bool Playing = !g_Config.m_DbgStress &&')
    replace(cc, 'Client()->State() == IClient::STATE_ONLINE)\n\t{\n\t\tconst int Lead', 'Client()->State() == IClient::STATE_ONLINE;\n\tif(g_Config.m_ClAvoid && Playing)\n\t{\n\t\tconst int Lead')
    anchor = '\tif(g_Config.m_ClAvoid && Playing)'
    replace(cc, anchor, """	const int Dummy = g_Config.m_ClDummy;
	const auto &Last = m_aLastData[Dummy];
	const bool ManualWeapon = EffectiveInput.m_Fire != Last.m_Fire ||
		EffectiveInput.m_NextWeapon != Last.m_NextWeapon ||
		EffectiveInput.m_PrevWeapon != Last.m_PrevWeapon ||
		EffectiveInput.m_WantedWeapon != Last.m_WantedWeapon;
""" + anchor)
    anchor = '\tSend = Send || Applied || m_aAvoidApplied[g_Config.m_ClDummy];'
    replace(cc, anchor, '''
	const bool Hammer = m_aAutoHammer[Dummy].Apply(GameClient()->m_PredictedWorld,
		GameClient()->m_Snap.m_LocalClientId, EffectiveInput,
		Playing && g_Config.m_ClAvoidAutoHammer && (!Applied || (m_Avoid.SteeringOnly() && !Air && !Aim)) && !ManualWeapon &&
		GameClient()->m_Snap.m_pLocalCharacter->m_Weapon == WEAPON_HAMMER);
	if(Hammer)
		m_aInputData[Dummy].m_Fire = EffectiveInput.m_Fire;
	Applied = Applied || Hammer;
''' + anchor)
    replace(cc, 'void CControls::OnReset()\n{\n\tm_Avoid.Reset();', 'void CControls::OnReset()\n{\n\tm_Avoid.Reset();\n\tfor(auto &Hammer : m_aAutoHammer) Hammer.Reset();')
    replace(cc, 'void CControls::OnPlayerDeath()\n{\n\tm_Avoid.Reset();', 'void CControls::OnPlayerDeath()\n{\n\tm_Avoid.Reset();\n\tm_aAutoHammer[g_Config.m_ClDummy].Reset();')
    gc = 'src/game/client/gameclient.cpp'
    replace(gc, 'void CGameClient::OnDummyDisconnect()\n{', 'void CGameClient::OnDummyDisconnect()\n{\n\tm_Controls.m_aAutoHammer[1].Reset();')
