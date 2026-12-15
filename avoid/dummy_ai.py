"""Connect the independent dummy planner to the background connection only."""
def install(replace):
    h = 'src/game/client/gameclient.h'
    replace(h, 'CNetObj_PlayerInput m_DummyInput;', 'CNetObj_PlayerInput m_DummyInput;\n\tCDummyAI m_DummyAI;')
    # controls.h is included by gameclient.h; the planner is self-contained.
    ch = 'src/game/client/components/controls.h'
    replace(ch, '#include <game/client/avoid/hook_aim.h>', '#include <game/client/avoid/hook_aim.h>\n#include <game/client/avoid/dummy_ai.h>')
    cc = 'src/game/client/components/controls.cpp'
    # Prevent stock copy/control from overwriting the AI's wire counter.
    replace(cc, 'if(g_Config.m_ClDummyCopyMoves)\n\t\t{', 'if(g_Config.m_ClDummyCopyMoves && (g_Config.m_ClDummy || !g_Config.m_ClAvoidDummyMode))\n\t\t{')
    replace(cc, 'if(g_Config.m_ClDummyControl)\n\t\t{', 'if(g_Config.m_ClDummyControl && (g_Config.m_ClDummy || !g_Config.m_ClAvoidDummyMode))\n\t\t{')
    gc = 'src/game/client/gameclient.cpp'
    anchor = '\tif(!g_Config.m_ClDummyHammer)\n\t{'
    replace(gc, anchor, '''	if(!g_Config.m_ClDummy && g_Config.m_ClAvoidDummyMode && Client()->State() == IClient::STATE_ONLINE)
	{
		if(m_DummyFire != 0)
		{
			m_DummyInput.m_Fire = (m_HammerInput.m_Fire + 1) & ~1;
			m_DummyFire = 0;
		}
		std::array<bool,MAX_CLIENTS> Allowed{};
		for(int i=0;i<MAX_CLIENTS;++i)
			{
				m_DummyAI.Identity(i,m_aClients[i].m_Active?m_aClients[i].m_aName:"");
				Allowed[i]=dummy_ai::AllowedName(g_Config.m_ClAvoidDummyWhitelist,m_aClients[i].m_aName);
			}
		if(!m_Snap.m_pGameInfoObj || IsWorldPaused() || m_Snap.m_SpecInfo.m_Active)
		{
			m_DummyInput.m_Direction=m_DummyInput.m_Jump=m_DummyInput.m_Hook=0;
			m_DummyInput.m_Fire=dummy_ai::Fire(m_DummyInput.m_Fire,false,INPUT_STATE_MASK);
			m_DummyAI.Reset();
		}
		else
			m_DummyInput=m_DummyAI.Step(m_PredictedWorld,m_aLocalIds[1],m_aLocalIds[0],
				g_Config.m_ClAvoidDummyMode,Allowed,m_DummyInput,Client()->FrameTimeAverage(),&m_Controls.m_AiBudget);
		mem_copy(pData,&m_DummyInput,sizeof(m_DummyInput));
		return sizeof(m_DummyInput);
	}
	if(m_DummyAI.Owned())
	{
		m_DummyAI.Reset();
		m_DummyInput.m_Direction=m_DummyInput.m_Jump=m_DummyInput.m_Hook=0;
		m_DummyInput.m_Fire=dummy_ai::Fire(m_DummyInput.m_Fire,false,INPUT_STATE_MASK);
		mem_copy(pData,&m_DummyInput,sizeof(m_DummyInput));
		return sizeof(m_DummyInput);
	}
''' + anchor)
    replace(gc, 'void CGameClient::OnDummySwap()\n{', 'void CGameClient::OnDummySwap()\n{\n\tif(m_DummyAI.Owned())\n\t{\n\t\tm_DummyInput.m_Direction=m_DummyInput.m_Jump=m_DummyInput.m_Hook=0;\n\t\tm_DummyInput.m_Fire=dummy_ai::Fire(m_DummyInput.m_Fire,false,INPUT_STATE_MASK);\n\t\tm_Controls.m_aInputData[g_Config.m_ClDummy].m_Direction=0;\n\t\tm_Controls.m_aInputData[g_Config.m_ClDummy].m_Jump=0;\n\t\tm_Controls.m_aInputData[g_Config.m_ClDummy].m_Hook=0;\n\t}\n\tm_DummyAI.Reset();\n\tg_Config.m_ClAvoidDummyMode=0;')
    replace(gc, 'void CGameClient::OnConnected()\n{', 'void CGameClient::OnConnected()\n{\n\tm_DummyAI.Reset();\n\tg_Config.m_ClAvoidDummyMode=0;')
    replace(gc, 'void CGameClient::OnReset()\n{', 'void CGameClient::OnReset()\n{\n\tm_DummyAI.Reset();\n\tg_Config.m_ClAvoidDummyMode=0;')
    replace(gc, 'void CGameClient::OnDummyDisconnect()\n{', 'void CGameClient::OnDummyDisconnect()\n{\n\tm_DummyAI.Reset();\n\tg_Config.m_ClAvoidDummyMode=0;')
    hud='src/game/client/components/hud.cpp'
    anchor='\t\t\tif(g_Config.m_ClShowhudHealthAmmo)'
    replace(hud,anchor,'''			if(g_Config.m_ClAvoidDummyMode && !g_Config.m_ClDummy && Client()->State()==IClient::STATE_ONLINE)
				TextRender()->Text(5.0f,107.0f,6.0f,GameClient()->m_DummyAI.Status(),-1.0f);
''' + anchor)
