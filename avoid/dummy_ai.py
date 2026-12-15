"""Legion input by physical connection, independent of the selected camera."""
def install(replace):
    h = 'src/game/client/gameclient.h'
    replace(h, 'CNetObj_PlayerInput m_DummyInput;', '''CNetObj_PlayerInput m_DummyInput;
	CDummyAI m_DummyAI, m_MainAI;
	bool m_aLegionOwned[dummy_ai::Slots]{};
	bool m_aLegionRelease[dummy_ai::Slots]{};
	CDummyAI m_aExtraAI[3];
	int m_LegionView=0;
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
	return Slot==0?dummy_ai::MainMode(g_Config.m_ClAvoidMainMode):Slot==1?g_Config.m_ClAvoidDummyMode:
		Slot==2?g_Config.m_ClLegionMode2:Slot==3?g_Config.m_ClLegionMode3:Slot==4?g_Config.m_ClLegionMode4:dummy_ai::Off;
}

void CGameClient::LegionStop()
{
	// Ownership remains until the next wire callback sends a neutral release.
	for(int i=0;i<dummy_ai::Slots;++i)
		m_aLegionRelease[i]=m_aLegionOwned[i];
	g_Config.m_ClAvoidMainMode=0;
	g_Config.m_ClAvoidDummyMode=0;
	g_Config.m_ClLegionMode2=g_Config.m_ClLegionMode3=g_Config.m_ClLegionMode4=0;
}

void CGameClient::LegionDrop(int Slot)
{
	if(Slot<2 || Slot>=dummy_ai::Slots)return;
	m_aExtraAI[Slot-2].Reset();
	m_aLegionOwned[Slot]=m_aLegionRelease[Slot]=false;
	if(Slot==m_LegionView)m_LegionView=0;
	if(Slot==2)g_Config.m_ClLegionMode2=0;
	if(Slot==3)g_Config.m_ClLegionMode3=0;
	if(Slot==4)g_Config.m_ClLegionMode4=0;
}

int CGameClient::LegionSnap(int Slot,int *pData)
{
	const bool Extra=Slot>=2;
	const bool Dummy=!Extra && Slot!=g_Config.m_ClDummy;
	auto &AI=Slot==0?m_MainAI:Slot==1?m_DummyAI:m_aExtraAI[Slot-2];
	const int Rescue[]={g_Config.m_ClLegionRescue0,g_Config.m_ClLegionRescue1,g_Config.m_ClLegionRescue2,g_Config.m_ClLegionRescue3,g_Config.m_ClLegionRescue4};
	const int Follow[]={0,g_Config.m_ClAvoidFollowMain,g_Config.m_ClLegionFollow2,g_Config.m_ClLegionFollow3,g_Config.m_ClLegionFollow4};
	const int Dist[]={0,0,g_Config.m_ClLegionDistance2,g_Config.m_ClLegionDistance3,g_Config.m_ClLegionDistance4};
	const int Mode=m_aLegionRelease[Slot]?0:LegionMode(Slot);
	if(Client()->State()==IClient::STATE_ONLINE)
	{
		const int Self=Extra?Client()->LegionId(Slot):m_aLocalIds[Slot];
		if(Slot==1 && !Client()->DummyConnected())return 0;
		const bool Valid=Self>=0 && Self<MAX_CLIENTS;
		if(!Extra && !Valid && !m_aLegionOwned[Slot])return 0;
		CNetObj_PlayerInput Previous=Extra?CNetObj_PlayerInput{}:Dummy?m_DummyInput:m_Controls.m_aInputData[Slot];
		// Wire history is indexed relative to the selected connection. Never use
		// a manual button counter from a different character after switching.
		if(const int *pPrevious=Client()->LegionInput(Client()->PredGameTick(g_Config.m_ClDummy),Slot))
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
				if(!Extra && !Dummy)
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
			for(int s=0;s<dummy_ai::Slots;++s)
			{
				if(s==1 && !Client()->DummyConnected())continue;
				Ids[s]=s<2?m_aLocalIds[s]:Client()->LegionId(s);
				if(Ids[s]>=0 && Ids[s]<MAX_CLIENTS)Allowed[Ids[s]]=true;
				Helpers[s]=Rescue[s] && !m_aLegionRelease[s] && dummy_ai::RescueEnabled(LegionMode(s),g_Config.m_ClAvoidDummyAutoRescue);
				if(Ids[s]>=0 && LegionMode(s))++Active;
			}
			const int Other=Ids[0];
			const int Owner=Other>=0 && m_PredictedWorld.GetCharacterById(Other)?Other:Self;
			if(Valid && m_Snap.m_pGameInfoObj && !IsWorldPaused() && !(m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_GAMEOVER) &&
				!m_Snap.m_SpecInfo.m_Active && !g_Config.m_DbgStress)
			{
				const int Assigned=!Rescue[Slot]?-1:Active>1?CDummyAI::AssignRescue(m_PredictedWorld,Ids,Helpers,Allowed)[Slot]:-2;
				Out=AI.Step(m_PredictedWorld,Self,Owner,Mode,Allowed,Previous,Client()->FrameTimeAverage(),
					&m_Controls.m_AiBudget,Follow[Slot]!=0,
					LegionMode(g_Config.m_ClDummy)==0,Active>1?dummy_ai::Share(Client()->FrameTimeAverage(),Active):0,Assigned,Dist[Slot],&Ids);
				Out.m_NextWeapon=Previous.m_NextWeapon;
				Out.m_PrevWeapon=Previous.m_PrevWeapon;
			}
			else AI.Reset(); // suspend motion while world unavailable, keep selected mode
		}
		else
		{
			if(m_aLegionOwned[Slot])AI.Reset();
			m_aLegionOwned[Slot]=false;m_aLegionRelease[Slot]=false;
			if(Extra){mem_copy(pData,&Out,sizeof(Out));return sizeof(Out);}
			m_Controls.ResetInput(Slot);
			m_Controls.m_aInputData[Slot]=Out;
			if(Dummy)m_DummyFire=0;
		}
		if(Extra){mem_copy(pData,&Out,sizeof(Out));return sizeof(Out);}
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
	return 0;
}

'''+anchor+'''
	const int Slot=dummy_ai::ConnectionSlot(g_Config.m_ClDummy,Dummy);
	if((LegionMode(Slot) || m_aLegionOwned[Slot]) && Client()->State()==IClient::STATE_ONLINE)
		return LegionSnap(Slot,pData);
''')
    # Preserve per-character modes through stock camera switching. Reset only
    # the selected-character Avoid cache, not the two independent AI planners.
    replace(gc,'void CGameClient::OnDummySwap()\n{','void CGameClient::OnDummySwap()\n{\n\tm_Controls.m_Avoid.Reset();')
    for fn in ('OnConnected','OnReset'):
        anchor=f'void CGameClient::{fn}()\n{{'
        replace(gc,anchor,anchor+'\n\tLegionStop();for(int s=2;s<dummy_ai::Slots;++s)LegionDrop(s);m_MainAI.Reset();m_DummyAI.Reset();\n\tm_aLegionOwned[0]=m_aLegionOwned[1]=false;m_aLegionRelease[0]=m_aLegionRelease[1]=false;')
    replace(gc,'void CGameClient::OnDummyDisconnect()\n{','void CGameClient::OnDummyDisconnect()\n{\n\tm_DummyAI.Reset();m_aLegionOwned[1]=m_aLegionRelease[1]=false;\n\tg_Config.m_ClAvoidDummyMode=0;')
    replace(cc,'void CControls::OnConsoleInit()\n{','void CControls::OnConsoleInit()\n{\n\tConsole()->Register("legion_stop", "", CFGFLAG_CLIENT, [](IConsole::IResult *, void *pUser) { static_cast<CControls *>(pUser)->GameClient()->LegionStop(); }, this, "Stop all Legion AI controllers");')
    anchor='const bool Aim = m_aHookAim[Dummy].Apply'
    replace(cc,anchor,'''bool aLegionAllies[MAX_CLIENTS]{};
	if(Playing && (g_Config.m_ClAvoidAutoHammer || g_Config.m_ClAvoidHookAim))
	{
		for(int s=0;s<dummy_ai::Slots;++s)
		{
			const int Id=s<2?GameClient()->m_aLocalIds[s]:Client()->LegionId(s);
			if(Id>=0 && Id<MAX_CLIENTS)aLegionAllies[Id]=true;
		}
		if(g_Config.m_ClAvoidDummyWhitelist[0])
			for(int i=0;i<MAX_CLIENTS;++i)
			{
				const auto &Tee=GameClient()->m_aClients[i];
				if(Tee.m_Active && dummy_ai::AllowedName(g_Config.m_ClAvoidDummyWhitelist,Tee.m_aName))aLegionAllies[i]=true;
			}
	}
	'''+anchor)
    replace(cc,'m_aInputData[Dummy].m_Hook != 0);','m_aInputData[Dummy].m_Hook != 0,aLegionAllies);')
    replace(cc,'GameClient()->m_Snap.m_pLocalCharacter->m_Weapon == WEAPON_HAMMER);','GameClient()->m_Snap.m_pLocalCharacter->m_Weapon == WEAPON_HAMMER,aLegionAllies);')
    hud='src/game/client/components/hud.cpp'
    anchor='\t\t\tif(g_Config.m_ClShowhudHealthAmmo)'
    replace(hud,anchor,'''\t\t\tif((g_Config.m_ClAvoidDummyMode || g_Config.m_ClAvoidMainMode) && Client()->State()==IClient::STATE_ONLINE)
				TextRender()->Text(5.0f,107.0f,6.0f,g_Config.m_ClAvoidMainMode?GameClient()->m_MainAI.Status():GameClient()->m_DummyAI.Status(),-1.0f);
''' + anchor)
