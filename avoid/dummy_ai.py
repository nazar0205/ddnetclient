"""Legion input by physical connection, independent of the selected camera."""
def install(replace):
    h = 'src/game/client/gameclient.h'
    replace(h, 'CNetObj_PlayerInput m_DummyInput;', '''CNetObj_PlayerInput m_DummyInput;
	CDummyAI m_DummyAI, m_MainAI;
	CDummyAI::Squad m_LegionSquad{};
	bool m_aLegionOwned[dummy_ai::Slots]{};
	bool m_aLegionRelease[dummy_ai::Slots]{};
	CDummyAI m_aExtraAI[dummy_ai::Slots-2];
	int m_LegionView=0;
	int m_aLegionCpuUs[dummy_ai::Slots]{};
	bool LegionSelect(int Slot);
	void LegionStop();
	int LegionMode(int Slot) const;''')
    ch = 'src/game/client/components/controls.h'
    replace(ch, '#include <game/client/avoid/hook_aim.h>', '#include <game/client/avoid/hook_aim.h>\n#include <game/client/avoid/dummy_ai.h>')
    for field in ('m_aHookAim','m_aAutoHammer'):
        replace(ch,field+'[NUM_DUMMIES]',field+'[dummy_ai::Slots]')
    cc = 'src/game/client/components/controls.cpp'
    replace(ch, 'int SnapInput(int *pData);', '''int SnapInput(int *pData);
	CNetObj_PlayerInput m_LegionManual{};
	int m_LegionManualSlot=-1,m_LegionLeft=0,m_LegionRight=0;
	void ClearLegionManual();
	int *LegionInputVariable(int *pNative);''')
    replace(cc,'for(auto &Aim : m_aHookAim) Aim.Reset();','for(auto &Aim : m_aHookAim) Aim.Reset();\n\tClearLegionManual();')
    replace(cc,'m_aHookAim[g_Config.m_ClDummy].Reset();','m_aHookAim[g_Config.m_ClDummy].Reset();\n\tClearLegionManual();')
    replace(cc,'*pState->m_apVariables[g_Config.m_ClDummy] = Stroke;', '''int *pVariable=pState->m_pControls->LegionInputVariable(pState->m_apVariables[g_Config.m_ClDummy]);
	if(!pVariable)return;
	*pVariable=Stroke;''')
    replace(cc,'int *pVariable = pState->m_apVariables[g_Config.m_ClDummy];','int *pVariable = pState->m_pControls->LegionInputVariable(pState->m_apVariables[g_Config.m_ClDummy]);\n\tif(!pVariable)return;')
    replace(cc,'*pSet->m_apVariables[g_Config.m_ClDummy] = pSet->m_Value;', '''if(int *pVariable=pSet->m_pControls->LegionInputVariable(pSet->m_apVariables[g_Config.m_ClDummy]))
			*pVariable=pSet->m_Value;''')
    replace(cc,'pSet->m_pControls->m_aInputData[g_Config.m_ClDummy].m_WantedWeapon = 0;', '''if(int *pWeapon=pSet->m_pControls->LegionInputVariable(&pSet->m_pControls->m_aInputData[g_Config.m_ClDummy].m_WantedWeapon))
		*pWeapon=0;''')
    replace(cc,'int CControls::SnapInput(int *pData)\n{','''void CControls::ClearLegionManual()
{
	if(m_LegionManualSlot>=2 && m_LegionManualSlot<dummy_ai::Slots)
	{
		m_Avoid.Reset();
		m_AirHold.Reset();
		g_Config.m_ClAvoidAirHold=0;
		m_aHookAim[m_LegionManualSlot].Reset();
		m_aAutoHammer[m_LegionManualSlot].Reset();
	}
	m_LegionManual={};m_LegionManualSlot=-1;
	m_LegionLeft=m_LegionRight=0;
}

int *CControls::LegionInputVariable(int *pNative)
{
	const int Slot=GameClient()->m_LegionView;
	if(Slot<2)return pNative;
	if(Slot>=dummy_ai::Slots || !dummy_ai::ManualSelected(Slot,m_LegionManualSlot,GameClient()->LegionMode(Slot),
		GameClient()->m_aLegionOwned[Slot],GameClient()->m_aLegionRelease[Slot]))return nullptr;
	const int Bank=g_Config.m_ClDummy;
	auto &Native=m_aInputData[Bank];
	if(pNative==&m_aInputDirectionLeft[Bank])return &m_LegionLeft;
	if(pNative==&m_aInputDirectionRight[Bank])return &m_LegionRight;
	if(pNative==&Native.m_Jump)return &m_LegionManual.m_Jump;
	if(pNative==&Native.m_Hook)return &m_LegionManual.m_Hook;
	if(pNative==&Native.m_Fire)return &m_LegionManual.m_Fire;
	if(pNative==&Native.m_NextWeapon)return &m_LegionManual.m_NextWeapon;
	if(pNative==&Native.m_PrevWeapon)return &m_LegionManual.m_PrevWeapon;
	if(pNative==&Native.m_WantedWeapon)return &m_LegionManual.m_WantedWeapon;
	return nullptr;
}

int CControls::SnapInput(int *pData)
{''')
    replace(cc,'if(g_Config.m_ClAutoswitchWeaponsOutOfAmmo &&','if(GameClient()->m_LegionView<2 && g_Config.m_ClAutoswitchWeaponsOutOfAmmo &&')
    replace(cc,'m_aTargetPos[g_Config.m_ClDummy] = GameClient()->m_LocalCharacterPos + m_aMousePos[g_Config.m_ClDummy] - DyncamOffsetDelta + DyncamOffsetDelta / Zoom;', '''const int View=Client()->LegionId(GameClient()->m_LegionView);
		if(View>=0 && GameClient()->m_Snap.m_aCharacters[View].m_Active)
			m_aTargetPos[g_Config.m_ClDummy]=GameClient()->m_aClients[View].m_RenderPos+m_aMousePos[g_Config.m_ClDummy];
		else
			m_aTargetPos[g_Config.m_ClDummy] = GameClient()->m_LocalCharacterPos + m_aMousePos[g_Config.m_ClDummy] - DyncamOffsetDelta + DyncamOffsetDelta / Zoom;''')
    for mode in ('CopyMoves','Control'):
        anchor=f'if(g_Config.m_ClDummy{mode})\n\t\t{{'
        replace(cc,anchor,f'if(g_Config.m_ClDummy{mode} && !GameClient()->LegionMode(!g_Config.m_ClDummy) && !GameClient()->m_aLegionOwned[!g_Config.m_ClDummy])\n\t\t{{')
    gc = 'src/game/client/gameclient.cpp'
    anchor='int CGameClient::OnSnapInput(int *pData, bool Dummy, bool Force)\n{'
    replace(gc,anchor,'''int CGameClient::LegionMode(int Slot) const
{
	return Slot==0?dummy_ai::MainMode(g_Config.m_ClAvoidMainMode):Slot==1?g_Config.m_ClAvoidDummyMode:
		Slot==2?g_Config.m_ClLegionMode2:Slot==3?g_Config.m_ClLegionMode3:dummy_ai::Off;
}

bool CGameClient::LegionSelect(int Slot)
{
	if(Slot<0 || Slot>=dummy_ai::Slots || Client()->State()!=IClient::STATE_ONLINE)return false;
	if(Slot==1 && !Client()->DummyConnected())return false;
	if(Slot>=2 && Client()->LegionId(Slot)<0)return false;
	// Re-selecting the controlled tee is not a switch. Leave held buttons,
	// the manual bank, and Avoid/HOLD state exactly as they were.
	if(Slot==dummy_ai::SelectedSlot(g_Config.m_ClDummy,m_LegionView))return true;
	m_Controls.ClearLegionManual();
	for(int s=0;s<2;++s)
	{
		m_Controls.ResetInput(s);
		m_Controls.m_aInputData[s].m_Hook=0;
		m_Controls.m_aLastData[s].m_Hook=0;
	}
	for(auto &Aim:m_Controls.m_aHookAim)Aim.Reset();
	for(auto &Hammer:m_Controls.m_aAutoHammer)Hammer.Reset();
	m_Controls.m_Avoid.Reset();
	m_Controls.m_AirHold.Reset();
	g_Config.m_ClAvoidAirHold=0;
	m_LegionView=Slot>=2?Slot:0;
	if(Slot<2)g_Config.m_ClDummy=Slot;
	return true;
}

void CGameClient::LegionStop()
{
	m_LegionSquad={};
	// Ownership remains until the next wire callback sends a neutral release.
	for(int i=0;i<dummy_ai::Slots;++i)
		m_aLegionRelease[i]=m_aLegionRelease[i] || m_aLegionOwned[i] || (i>=2 && m_Controls.m_LegionManualSlot==i);
	m_Controls.ClearLegionManual();
	for(int &Cost:m_aLegionCpuUs)Cost=0;
	g_Config.m_ClAvoidMainMode=0;
	g_Config.m_ClAvoidDummyMode=0;
	g_Config.m_ClLegionMode2=g_Config.m_ClLegionMode3=0;
}

void CGameClient::LegionDrop(int Slot)
{
	if(Slot<2 || Slot>=dummy_ai::Slots)return;
	m_LegionSquad={};
	m_aExtraAI[Slot-2].Reset();
	m_aLegionOwned[Slot]=m_aLegionRelease[Slot]=false;
	m_aLegionCpuUs[Slot]=0;
	if(Slot==m_LegionView){m_LegionView=0;m_Controls.ClearLegionManual();}
	if(Slot==2)g_Config.m_ClLegionMode2=0;
	if(Slot==3)g_Config.m_ClLegionMode3=0;
}

int CGameClient::LegionSnap(int Slot,int *pData)
{
	if(Slot<0 || Slot>=dummy_ai::Slots)return 0;
	// An unavailable or manually controlled slot issues no AI order.
	m_LegionSquad.orders[Slot]={};
	const bool Extra=Slot>=2;
	m_aLegionCpuUs[Slot]=0;
	const bool Dummy=!Extra && Slot!=g_Config.m_ClDummy;
	auto &AI=Slot==0?m_MainAI:Slot==1?m_DummyAI:m_aExtraAI[Slot-2];
	const int Rescue[]={g_Config.m_ClLegionRescue0,g_Config.m_ClLegionRescue1,g_Config.m_ClLegionRescue2,g_Config.m_ClLegionRescue3};
	const int Follow[]={0,g_Config.m_ClAvoidFollowMain,g_Config.m_ClLegionFollow2,g_Config.m_ClLegionFollow3};
	const int Dist[]={0,0,g_Config.m_ClLegionDistance2,g_Config.m_ClLegionDistance3};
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
			if(Extra && m_Controls.m_LegionManualSlot==Slot)m_Controls.ClearLegionManual();
			if(!m_aLegionOwned[Slot])
			{
				AI.Reset();
				if(!Extra && !Dummy && m_LegionView<2)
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
			int Active=0,Rescuers=0;
			for(int s=0;s<dummy_ai::Slots;++s)
			{
				if(s==1 && !Client()->DummyConnected())continue;
				Ids[s]=s<2?m_aLocalIds[s]:Client()->LegionId(s);
				if(Ids[s]>=0 && Ids[s]<MAX_CLIENTS)Allowed[Ids[s]]=true;
				if(Ids[s]>=0 && Ids[s]<MAX_CLIENTS && LegionMode(s) && !m_aLegionRelease[s] && m_PredictedWorld.GetCharacterById(Ids[s]))
				{
					++Active;
					if(Rescue[s] && dummy_ai::RescueEnabled(LegionMode(s),g_Config.m_ClAvoidDummyAutoRescue))
						Rescuers|=1<<s;
				}
			}
			const int Other=Ids[0];
			const bool Track=Mode==dummy_ai::Guardian || Follow[Slot] || Mode==dummy_ai::Hybrid;
			const int Owner=Other>=0 && (Track || m_PredictedWorld.GetCharacterById(Other))?Other:Self;
			if(Valid && m_Snap.m_pGameInfoObj && !IsWorldPaused() && !(m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_GAMEOVER) &&
				!m_Snap.m_SpecInfo.m_Active && !g_Config.m_DbgStress)
			{
				const int64_t CpuStart=time_get();
				const int ViewSlot=dummy_ai::SelectedSlot(g_Config.m_ClDummy,m_LegionView);
				const bool ManualAvoid=g_Config.m_ClAvoid && !LegionMode(ViewSlot);
				const int Slice=m_Controls.m_AiBudget.Slice(m_PredictedWorld.GameTick(),
					Client()->FrameTimeAverage(),Active,Slot,ManualAvoid);
				Out=AI.Step(m_PredictedWorld,Self,Owner,Mode,Allowed,Previous,Client()->FrameTimeAverage(),
					&m_Controls.m_AiBudget,Follow[Slot]!=0,
					Slice,Rescue[Slot]!=0,Dist[Slot],
					Active>1?&m_LegionSquad:nullptr,Ids,Rescuers,Slot);
				m_aLegionCpuUs[Slot]=(int)((time_get()-CpuStart)*1000000/time_freq());
				Out.m_NextWeapon=Previous.m_NextWeapon;
				Out.m_PrevWeapon=Previous.m_PrevWeapon;
			}
			else AI.Reset(); // suspend motion while world unavailable, keep selected mode
		}
		else
		{
			const bool Releasing=m_aLegionOwned[Slot] || m_aLegionRelease[Slot];
			if(m_aLegionOwned[Slot])AI.Reset();
			m_aLegionOwned[Slot]=false;m_aLegionRelease[Slot]=false;
			if(Extra)
			{
				const bool Manual=!Releasing && Slot==m_LegionView && Valid &&
					m_Snap.m_pGameInfoObj && !IsWorldPaused() &&
					!(m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_GAMEOVER) &&
					!m_Snap.m_SpecInfo.m_Active && !m_Chat.IsActive() && !m_Menus.IsActive() &&
					!m_Spectator.IsActive() && !g_Config.m_DbgStress &&
					m_PredictedWorld.GetCharacterById(Self);
				if(Manual)
				{
					if(m_Controls.m_LegionManualSlot!=Slot)
					{
						m_Controls.ClearLegionManual();
						m_Controls.m_LegionManualSlot=Slot;
						m_Controls.m_LegionManual=Out; // seed counters from this connection
						m_Controls.m_LegionManual.m_NextWeapon=(Previous.m_NextWeapon+(Previous.m_NextWeapon&1))&INPUT_STATE_MASK;
						m_Controls.m_LegionManual.m_PrevWeapon=(Previous.m_PrevWeapon+(Previous.m_PrevWeapon&1))&INPUT_STATE_MASK;
					}
					Out=m_Controls.m_LegionManual;
					Out.m_Direction=(m_Controls.m_LegionRight!=0)-(m_Controls.m_LegionLeft!=0);
					const auto Aim=m_Controls.m_aMousePos[g_Config.m_ClDummy];
					Out.m_TargetX=(int)Aim.x;Out.m_TargetY=(int)Aim.y;
					if(!Out.m_TargetX && !Out.m_TargetY)Out.m_TargetX=1;
					Out.m_PlayerFlags=PLAYERFLAG_PLAYING;
					// Manual assistance is independent of Legion targeting and rescue.
					const bool Free=Out.m_Fire==Previous.m_Fire && !(Out.m_Fire&1) &&
						Out.m_NextWeapon==Previous.m_NextWeapon && Out.m_PrevWeapon==Previous.m_PrevWeapon &&
						Out.m_WantedWeapon==Previous.m_WantedWeapon;
					const bool AimApplied=m_Controls.m_aHookAim[Slot].Apply(m_PredictedWorld,Self,Out,
						Free && g_Config.m_ClAvoidHookAim,Out.m_Hook!=0);
					const bool HandsFree=Free && !Out.m_Hook && !Out.m_Jump;
					if(!HandsFree)g_Config.m_ClAvoidAirHold=0;
					const float Frame=Client()->FrameTimeAverage();
					auto *pBudget=&m_Controls.m_AiBudget;
					const bool Balance=HandsFree && m_Controls.m_AirHold.Balance(m_PredictedWorld,Self,Out,
						g_Config.m_ClAvoidPrecisionBalance,pBudget,Frame);
					const bool Air=Balance || m_Controls.m_AirHold.Apply(m_PredictedWorld,Self,Out,
						g_Config.m_ClAvoidAirHold,HandsFree,Out.m_Direction,pBudget,Frame);
					const int Lead=Client()->PredGameTick(g_Config.m_ClDummy)-Client()->GameTick(g_Config.m_ClDummy);
					const bool Safe=g_Config.m_ClAvoid && m_Controls.m_Avoid.Override(m_PredictedWorld,Self,
						Out,Lead,Frame,Out.m_Fire!=Previous.m_Fire,pBudget);
					if(!g_Config.m_ClAvoid)m_Controls.m_Avoid.Reset();
					if(m_Controls.m_aAutoHammer[Slot].Apply(m_PredictedWorld,Self,Out,
						Free && !Air && (!Safe || m_Controls.m_Avoid.SteeringOnly()) && !AimApplied && g_Config.m_ClAvoidAutoHammer))
						m_Controls.m_LegionManual.m_Fire=Out.m_Fire;
				}
				else if(m_Controls.m_LegionManualSlot==Slot)m_Controls.ClearLegionManual();
				mem_copy(pData,&Out,sizeof(Out));return sizeof(Out);
			}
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
	if((LegionMode(Slot) || m_aLegionOwned[Slot] || m_aLegionRelease[Slot] || m_LegionView>=2) && Client()->State()==IClient::STATE_ONLINE)
		return LegionSnap(Slot,pData);
''')
    # Preserve per-character modes through stock camera switching. Reset only
    # the selected-character Avoid cache, not the two independent AI planners.
    replace(cc,'Playing && g_Config.m_ClAvoidHookAim && !ManualWeapon', 'Playing && GameClient()->m_LegionView<2 && g_Config.m_ClAvoidHookAim && !ManualWeapon')
    replace(cc,'Playing && g_Config.m_ClAvoidAutoHammer &&', 'Playing && GameClient()->m_LegionView<2 && g_Config.m_ClAvoidAutoHammer &&')
    replace(gc,'void CGameClient::OnDummySwap()\n{','void CGameClient::OnDummySwap()\n{\n\tm_Controls.m_Avoid.Reset();\n\tm_Controls.ClearLegionManual();m_LegionView=0;')
    for fn in ('OnConnected','OnReset'):
        anchor=f'void CGameClient::{fn}()\n{{'
        replace(gc,anchor,anchor+'\n\tLegionStop();for(int s=2;s<dummy_ai::Slots;++s)LegionDrop(s);m_MainAI.Reset();m_DummyAI.Reset();\n\tm_aLegionOwned[0]=m_aLegionOwned[1]=false;m_aLegionRelease[0]=m_aLegionRelease[1]=false;\n\tm_LegionView=0;m_Controls.ClearLegionManual();')
    replace(gc,'void CGameClient::OnDummyDisconnect()\n{','void CGameClient::OnDummyDisconnect()\n{\n\tm_LegionSquad={};m_DummyAI.Reset();m_aLegionOwned[1]=m_aLegionRelease[1]=false;\n\tg_Config.m_ClAvoidDummyMode=0;')
    replace(cc,'void CControls::OnConsoleInit()\n{','void CControls::OnConsoleInit()\n{\n\tConsole()->Register("legion_stop", "", CFGFLAG_CLIENT, [](IConsole::IResult *, void *pUser) { static_cast<CControls *>(pUser)->GameClient()->LegionStop(); }, this, "Stop all Legion AI controllers");')
    replace(cc,'void CControls::OnConsoleInit()\n{','''void CControls::OnConsoleInit()
{
	Console()->Register("legion_select", "i[slot]", CFGFLAG_CLIENT, [](IConsole::IResult *p, void *u) {
		auto *pControls=static_cast<CControls *>(u);
		if(!pControls->GameClient()->LegionSelect(p->GetInteger(0)))
			pControls->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD,"legion","Slot not connected or unavailable");
	},this,"Select a connected Legion character (0-3); Off uses manual controls");''')
    hud='src/game/client/components/hud.cpp'
    anchor='\t\t\tif(g_Config.m_ClShowhudHealthAmmo)'
    replace(hud,anchor,'''			if(Client()->State()==IClient::STATE_ONLINE)
			{
				auto *pGC=GameClient();
				const int Selected=dummy_ai::SelectedSlot(g_Config.m_ClDummy,pGC->m_LegionView);
				const int Slot=dummy_ai::StatusSlot(Selected,{pGC->LegionMode(0),pGC->LegionMode(1),pGC->LegionMode(2),pGC->LegionMode(3)});
				if(Slot>=0)
				{
					const auto &Controller=Slot==0?pGC->m_MainAI:Slot==1?pGC->m_DummyAI:pGC->m_aExtraAI[Slot-2];
					char aLegionStatus[128];
					if(g_Config.m_ClAvoidPerformanceHud)
						str_format(aLegionStatus,sizeof(aLegionStatus),"P%d  %s  %.2f ms",Slot+1,Controller.Status(),pGC->m_aLegionCpuUs[Slot]/1000.0);
					else
						str_format(aLegionStatus,sizeof(aLegionStatus),"P%d  %s",Slot+1,Controller.Status());
					TextRender()->Text(5.0f,107.0f,6.0f,aLegionStatus,-1.0f);
				}
			}
''' + anchor)
