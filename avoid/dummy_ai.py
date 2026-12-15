"""Legion phase 1: independent ownership of the two native connections."""
def install(replace):
    h = 'src/game/client/gameclient.h'
    replace(h, 'CNetObj_PlayerInput m_DummyInput;', '''CNetObj_PlayerInput m_DummyInput;
	CDummyAI m_DummyAI, m_MainAI;
	bool m_aLegionOwned[NUM_DUMMIES]{};
	bool m_aLegionRelease[NUM_DUMMIES]{};
	void LegionStop();
	int LegionMode(int Slot) const;''')
    ch = 'src/game/client/components/controls.h'
    replace(ch, '#include <game/client/avoid/hook_aim.h>', '#include <game/client/avoid/hook_aim.h>\n#include <game/client/avoid/dummy_ai.h>')
    cc = 'src/game/client/components/controls.cpp'
    for mode in ('CopyMoves','Control'):
        anchor=f'if(g_Config.m_ClDummy{mode})\n\t\t{{'
        replace(cc,anchor,f'if(g_Config.m_ClDummy{mode} && !GameClient()->LegionMode(!g_Config.m_ClDummy) && !GameClient()->m_aLegionOwned[!g_Config.m_ClDummy])\n\t\t{{')
    gc = 'src/game/client/gameclient.cpp'
    anchor='int CGameClient::OnSnapInput(int *pData, bool Dummy, bool Force)\n{'
    replace(gc,anchor,'''int CGameClient::LegionMode(int Slot) const
{
	return Slot==0?dummy_ai::MainMode(g_Config.m_ClAvoidMainMode):Slot==1?g_Config.m_ClAvoidDummyMode:dummy_ai::Off;
}

void CGameClient::LegionStop()
{
	// Ownership remains until the next wire callback sends a neutral release.
	for(int i=0;i<NUM_DUMMIES;++i)
		m_aLegionRelease[i]=m_aLegionOwned[i];
	g_Config.m_ClAvoidMainMode=0;
	g_Config.m_ClAvoidDummyMode=0;
}

'''+anchor+'''
	const int Slot=dummy_ai::ConnectionSlot(g_Config.m_ClDummy,Dummy);
	auto &AI=Slot==0?m_MainAI:m_DummyAI;
	const int Mode=m_aLegionRelease[Slot]?0:LegionMode(Slot);
	if((Mode || m_aLegionOwned[Slot]) && Client()->State()==IClient::STATE_ONLINE)
	{
		const int Self=m_aLocalIds[Slot];
		if(Slot==1 && !Client()->DummyConnected())return 0;
		const bool Valid=Self>=0 && Self<MAX_CLIENTS;
		if(!Valid && !m_aLegionOwned[Slot])return 0;
		CNetObj_PlayerInput Previous=Dummy?m_DummyInput:m_Controls.m_aInputData[Slot];
		// Wire history is indexed relative to the selected connection. Never use
		// a manual button counter from a different character after switching.
		if(const int *pPrevious=Client()->GetInput(Client()->PredGameTick(g_Config.m_ClDummy),Dummy))
			mem_copy(&Previous,pPrevious,sizeof(Previous));
		CNetObj_PlayerInput Out{};
		Out.m_PlayerFlags=PLAYERFLAG_PLAYING;
		Out.m_TargetX=1;
		Out.m_Fire=dummy_ai::Fire(Previous.m_Fire,false,INPUT_STATE_MASK);
		Out.m_NextWeapon=Previous.m_NextWeapon;
		Out.m_PrevWeapon=Previous.m_PrevWeapon;
		if(Mode)
		{
			if(!m_aLegionOwned[Slot])
			{
				AI.Reset();
				if(!Dummy)
				{
					m_Controls.m_Avoid.Reset();
					m_Controls.m_AirHold.Reset();
					g_Config.m_ClAvoidAirHold=0;
					m_Controls.m_aAutoHammer[Slot].Reset();
					m_Controls.m_aHookAim[Slot].Reset();
				}
			}
			m_aLegionOwned[Slot]=true;
			if(Dummy)m_DummyFire=0;
			std::array<bool,MAX_CLIENTS> Allowed{};
			for(int i=0;i<MAX_CLIENTS;++i)
			{
				AI.Identity(i,m_aClients[i].m_Active?m_aClients[i].m_aName:"");
				Allowed[i]=m_aClients[i].m_Active && dummy_ai::AllowedName(g_Config.m_ClAvoidDummyWhitelist,m_aClients[i].m_aName);
			}
			for(int Id:m_aLocalIds)if(Id>=0&&Id<MAX_CLIENTS)Allowed[Id]=true;
			std::array<int,dummy_ai::Slots> Ids;
			Ids.fill(-1);
			std::array<bool,dummy_ai::Slots> Helpers{};
			int Active=0;
			for(int s=0;s<NUM_DUMMIES;++s)
			{
				if(s==1 && !Client()->DummyConnected())continue;
				Ids[s]=m_aLocalIds[s];
				Helpers[s]=dummy_ai::RescueEnabled(LegionMode(s),g_Config.m_ClAvoidDummyAutoRescue);
				if(Ids[s]>=0 && LegionMode(s))++Active;
			}
			const int Other=Ids[0];
			const int Owner=Other>=0 && m_PredictedWorld.GetCharacterById(Other)?Other:Self;
			if(Valid && m_Snap.m_pGameInfoObj && !IsWorldPaused() && !(m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_GAMEOVER) &&
				!m_Snap.m_SpecInfo.m_Active && !g_Config.m_DbgStress)
			{
				const int Assigned=Active>1?CDummyAI::AssignRescue(m_PredictedWorld,Ids,Helpers,Allowed)[Slot]:-2;
				Out=AI.Step(m_PredictedWorld,Self,Owner,Mode,Allowed,Previous,Client()->FrameTimeAverage(),
					&m_Controls.m_AiBudget,Slot==1 && g_Config.m_ClAvoidFollowMain,
					LegionMode(g_Config.m_ClDummy)==0,Active>1?dummy_ai::Share(Client()->FrameTimeAverage(),Active):0,Assigned,0,&Ids);
				Out.m_NextWeapon=Previous.m_NextWeapon;
				Out.m_PrevWeapon=Previous.m_PrevWeapon;
			}
			else AI.Reset(); // suspend motion while world unavailable, keep selected mode
		}
		else
		{
			AI.Reset();m_aLegionOwned[Slot]=false;m_aLegionRelease[Slot]=false;
			m_Controls.ResetInput(Slot);
			m_Controls.m_aInputData[Slot]=Out;
			if(Dummy)m_DummyFire=0;
		}
		// Synchronize manual counter baselines without applying manual movement.
		m_Controls.m_aInputData[Slot].m_Fire=Out.m_Fire;
		m_Controls.m_aInputData[Slot].m_NextWeapon=Out.m_NextWeapon;
		m_Controls.m_aInputData[Slot].m_PrevWeapon=Out.m_PrevWeapon;
		m_Controls.m_aLastData[Slot]=Out;
		if(Dummy)
		{
			m_DummyInput=Out;
			m_HammerInput=Out;
		}
		mem_copy(pData,&Out,sizeof(Out));
		return sizeof(Out);
	}
''')
    # Preserve per-character modes through stock camera switching. Reset only
    # the selected-character Avoid cache, not the two independent AI planners.
    replace(gc,'void CGameClient::OnDummySwap()\n{','void CGameClient::OnDummySwap()\n{\n\tm_Controls.m_Avoid.Reset();')
    for fn in ('OnConnected','OnReset'):
        anchor=f'void CGameClient::{fn}()\n{{'
        replace(gc,anchor,anchor+'\n\tLegionStop();m_MainAI.Reset();m_DummyAI.Reset();\n\tm_aLegionOwned[0]=m_aLegionOwned[1]=false;m_aLegionRelease[0]=m_aLegionRelease[1]=false;')
    replace(gc,'void CGameClient::OnDummyDisconnect()\n{','void CGameClient::OnDummyDisconnect()\n{\n\tm_DummyAI.Reset();m_aLegionOwned[1]=m_aLegionRelease[1]=false;\n\tg_Config.m_ClAvoidDummyMode=0;')
    replace(cc,'void CControls::OnConsoleInit()\n{','void CControls::OnConsoleInit()\n{\n\tConsole()->Register("legion_stop", "", CFGFLAG_CLIENT, [](IConsole::IResult *, void *pUser) { static_cast<CControls *>(pUser)->GameClient()->LegionStop(); }, this, "Stop all Legion AI controllers");')
    hud='src/game/client/components/hud.cpp'
    anchor='\t\t\tif(g_Config.m_ClShowhudHealthAmmo)'
    replace(hud,anchor,'''\t\t\tif((g_Config.m_ClAvoidDummyMode || g_Config.m_ClAvoidMainMode) && Client()->State()==IClient::STATE_ONLINE)
				TextRender()->Text(5.0f,107.0f,6.0f,g_Config.m_ClAvoidMainMode?GameClient()->m_MainAI.Status():GameClient()->m_DummyAI.Status(),-1.0f);
''' + anchor)
