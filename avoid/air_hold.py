"""Install the optional Air Hold and the non-repeating Android toggle."""
def install(replace):
    ch='src/game/client/components/controls.h'
    replace(ch,'#include <game/client/avoid/dummy_ai.h>','#include <game/client/avoid/dummy_ai.h>\n#include <game/client/avoid/air_hold.h>')
    replace(ch,'\tCAvoid m_Avoid;','\tCAvoid m_Avoid;\n\tCAirHold m_AirHold;')
    cc='src/game/client/components/controls.cpp'
    anchor='\tif(g_Config.m_ClAvoid && Playing)'
    replace(cc,anchor,'''	// Only the selected manual connection owns the HOLD target. Replay the
	// effective command through Avoid, including an automatic terrain hook.
	const bool LocalView=GameClient()->m_LegionView<2;
	const auto &Manual=m_aInputData[Dummy];
	const bool HandsFree=Playing && !Manual.m_Jump && !Manual.m_Hook &&
		!(Manual.m_Fire&1) && !ManualWeapon && Manual.m_Fire==Last.m_Fire;
	if(LocalView && !HandsFree)g_Config.m_ClAvoidAirHold=0;
	const bool Balance=LocalView && HandsFree && m_AirHold.Balance(GameClient()->m_PredictedWorld,
		GameClient()->m_Snap.m_LocalClientId,EffectiveInput,g_Config.m_ClAvoidPrecisionBalance,
		&m_AiBudget,Client()->FrameTimeAverage());
	const bool Air=Balance || (LocalView && m_AirHold.Apply(GameClient()->m_PredictedWorld,
		GameClient()->m_Snap.m_LocalClientId, EffectiveInput,
		g_Config.m_ClAvoidAirHold, HandsFree, Manual.m_Direction, &m_AiBudget, Client()->FrameTimeAverage()));
	if(g_Config.m_ClAvoid && Playing && LocalView)''')
    replace(cc,'\telse\n\t\tm_Avoid.Reset();\n\n\tApplied = Applied || Aim;', '''	else if(LocalView)
		m_Avoid.Reset();
	Applied = Applied || Air || Aim;''')
    replace(cc,'void CControls::OnReset()\n{\n\tm_Avoid.Reset();','void CControls::OnReset()\n{\n\tm_Avoid.Reset();\n\tm_AirHold.Reset();\n\tg_Config.m_ClAvoidAirHold=0;')
    replace(cc,'void CControls::OnPlayerDeath()\n{\n\tm_Avoid.Reset();','void CControls::OnPlayerDeath()\n{\n\tm_Avoid.Reset();\n\tm_AirHold.Reset();\n\tg_Config.m_ClAvoidAirHold=0;')
    gc='src/game/client/gameclient.cpp'
    replace(gc,'void CGameClient::OnDummySwap()\n{','void CGameClient::OnDummySwap()\n{\n\tm_Controls.m_AirHold.Reset();\n\tg_Config.m_ClAvoidAirHold=0;')
    tp='src/game/client/components/touch_controls.cpp'
    replace(tp,'if(m_Command == "toggle cl_avoid 0 1")\n\t\treturn {CButtonLabel::EType::PLAIN, g_Config.m_ClAvoid ? "Avoid ON" : "Avoid OFF"};', '''if(m_Command == "toggle cl_avoid 0 1")
		return {CButtonLabel::EType::PLAIN, g_Config.m_ClAvoid ? "Avoid ON" : "Avoid OFF"};
	if(m_Command == "toggle cl_avoid_air_hold 0 1")
		return {CButtonLabel::EType::PLAIN, g_Config.m_ClAvoidAirHold ? "HOLD ON" : "HOLD"};''')
    replace(tp,'if(m_Command == "toggle cl_avoid 0 1")\n\t\treturn;', 'if(m_Command == "toggle cl_avoid 0 1" || m_Command == "toggle cl_avoid_air_hold 0 1")\n\t\treturn;')
    th=tp[:-3]+'h'
    replace(th,'virtual bool IsAvoid() const { return false; }','virtual bool IsAvoid() const { return false; }\n\t\tvirtual bool IsAirHold() const { return false; }')
    replace(th,'bool IsAvoid() const override { return m_Command == "toggle cl_avoid 0 1"; }','bool IsAvoid() const override { return m_Command == "toggle cl_avoid 0 1"; }\n\t\tbool IsAirHold() const override { return m_Command == "toggle cl_avoid_air_hold 0 1"; }')
    replace(tp,'if(m_pBehavior->IsAvoid() && !m_pTouchControls->m_EditingActive)','if(m_pBehavior->IsAirHold() && !m_pTouchControls->m_EditingActive)\n\t\tButtonColor = g_Config.m_ClAvoidAirHold ? ColorRGBA(0.04f, 0.53f, 0.37f, 0.8f) : ColorRGBA(0.12f, 0.16f, 0.22f, 0.65f);\n\tif(m_pBehavior->IsAvoid() && !m_pTouchControls->m_EditingActive)')
    hud='src/game/client/components/hud.cpp'
    anchor='\t\t\tif(g_Config.m_ClShowhudHealthAmmo)'
    replace(hud,anchor,'''			if(g_Config.m_ClAvoidAirHold && Client()->State()==IClient::STATE_ONLINE)
				TextRender()->Text(5.0f,114.0f,6.0f,GameClient()->m_Controls.m_AirHold.Status(),-1.0f);
''' + anchor)
