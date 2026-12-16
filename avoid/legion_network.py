"""Extend DDNet's game sockets without changing the native pair of manual input banks."""
def install(get, replace):
    api='src/engine/client.h'
    h='src/engine/client/client.h'
    c='src/engine/client/client.cpp'
    gh='src/game/client/gameclient.h'
    gc='src/game/client/gameclient.cpp'
    def before(path,anchor,code):
        replace(path,anchor,code+anchor)
    def after(path,anchor,code):
        replace(path,anchor,anchor+code)
    # The contact socket is outside the contiguous range of playable connections.
    before(api,'enum EClientState','static constexpr int LEGION_SLOTS=4;\n\t')
    replace(api,'CONN_CONTACT,','CONN_CONTACT = LEGION_SLOTS,')
    for path in (api,h):
        for line in get(path).splitlines():
            if '[NUM_DUMMIES]' in line:
                replace(path,line,line.replace('[NUM_DUMMIES]','[LEGION_SLOTS]').replace('{-1, -1}', '{-1, -1, -1, -1}'))
    before(api,'virtual int *GetInput(','''virtual int LegionId(int) const { return -1; }
	virtual int *LegionInput(int, int) const { return nullptr; }
	''')
    before(api,'virtual int OnSnapInput(','''virtual int LegionSnap(int, int *) { return 0; }
	virtual void LegionDrop(int) {}
	''')
    before(h,'int *GetInput(','''int LegionId(int Slot) const override;
	int *LegionInput(int Tick,int Slot) const override;
	void LegionConnect(int Slot);
	void LegionDisconnect(int Slot);
	struct CLegionPeer
	{
		bool m_Open=false, m_Sent=false;
		int m_Id=-1,m_CrcErrors=0;
		float m_Start=0;
	};
	CLegionPeer m_aPeers[LEGION_SLOTS]{};
	''')
    before(gh,'int OnSnapInput(','''int LegionSnap(int Slot,int *pData) override;
	void LegionDrop(int Slot) override;
	bool LegionPredictSolo(int Id) const;
	''')
    before(c,'int *CClient::GetInput(','''int CClient::LegionId(int Slot) const
{
	return Slot>=2 && Slot<LEGION_SLOTS && m_aPeers[Slot].m_Open ? m_aPeers[Slot].m_Id : -1;
}

void CClient::LegionDisconnect(int Slot)
{
	if(Slot<2 || Slot>=LEGION_SLOTS || !m_aPeers[Slot].m_Open)return;
	m_aNetClient[Slot].Disconnect(nullptr);
	m_aPeers[Slot]={};
	m_aapSnapshots[Slot][SNAP_PREV]=m_aapSnapshots[Slot][SNAP_CURRENT]=nullptr;
	m_aSnapshotStorage[Slot].PurgeAll();
	m_aSnapshotParts[Slot]=0;
	m_aSnapshotIncomingDataSize[Slot]=m_aCurrentRecvTick[Slot]=m_aReceivedSnapshots[Slot]=0;
	m_aAckGameTick[Slot]=-1;
	m_aCurGameTick[Slot]=m_aPrevGameTick[Slot]=m_aPredTick[Slot]=0;
	m_aDidPostConnect[Slot]=false;
	m_aCurrentInput[Slot]=0;
	for(auto &Input:m_aInputs[Slot])Input.m_Tick=-1;
	GameClient()->LegionDrop(Slot);
}

void CClient::LegionConnect(int Slot)
{
	if(Slot<2 || Slot>=LEGION_SLOTS || m_aPeers[Slot].m_Open)return;
	if(State()!=STATE_ONLINE || IsSixup() || !DummyAllowed() || DummyConnecting() ||
		(m_LastDummyConnectTime>0 && GlobalTime()<m_LastDummyConnectTime+5.f))
	{
		log_info("legion","Requires an online 0.6 server allowing dummies and five seconds between joins");
		return;
	}
	m_LastDummyConnectTime=GlobalTime();
	m_aPeers[Slot].m_Open=true;
	m_aPeers[Slot].m_Start=GlobalTime();
	for(auto &Input:m_aInputs[Slot])Input.m_Tick=-1;
	m_aInputtimeMarginGraphs[Slot].Init(-150.f,150.f);
	m_aGametimeMarginGraphs[Slot].Init(-150.f,150.f);
	m_aNetClient[Slot].Connect(m_aNetClient[CONN_MAIN].ServerAddress(),1);
}

''')
    replace(c,'int Best = -1;\n\tconst int d = IsDummy ^ g_Config.m_ClDummy;', '''return LegionInput(Tick,IsDummy ^ g_Config.m_ClDummy);
}

int *CClient::LegionInput(int Tick,int d) const
{
	if(d<0 || d>=LEGION_SLOTS)return nullptr;
	int Best = -1;''')
    replace(c,'int *pPort;\n\tconst char *pName;', 'int LegionPort=0;\n\tint *pPort;\n\tconst char *pName;')
    before(c,'case CONN_CONTACT:', '''case 2:
	case 3:
		pPort=&LegionPort;
		pName="legion";
		break;
	''')
    before(c,'m_pConsole->Register("dummy_connect"', '''m_pConsole->Register("legion_connect", "i[slot]", CFGFLAG_CLIENT, [](IConsole::IResult *p,void *u){
		static_cast<CClient *>(u)->LegionConnect(p->GetInteger(0));
	},this,"Connect an extra dummy (2-3) on an authorized training server");
	m_pConsole->Register("legion_disconnect", "i[slot]", CFGFLAG_CLIENT, [](IConsole::IResult *p,void *u){
		static_cast<CClient *>(u)->LegionDisconnect(p->GetInteger(0));
	},this,"Disconnect one extra dummy (2-3)");
	''')
    for anchor in ('m_aNetClient[CONN_MAIN].Disconnect(pReason);','// Unload the current map and reset all snapshots before loading a new map,'):
        before(c,anchor,'for(int s=2;s<LEGION_SLOTS;++s)LegionDisconnect(s);\n\t')
    before(c,'// process packets\n\tCNetChunk Packet;', '''for(int s=2;s<LEGION_SLOTS;++s)
	{
		auto &Peer=m_aPeers[s];
		if(!Peer.m_Open)continue;
		auto &Net=m_aNetClient[s];
		if(State()!=STATE_ONLINE || !DummyAllowed() || Net.State()==NETSTATE_OFFLINE ||
			(Peer.m_Id<0 && GlobalTime()-Peer.m_Start>15.f))
		{
			log_info("legion","Slot %d disconnected: %s",s,Net.ErrorString());
			LegionDisconnect(s);
			continue;
		}
		if(Peer.m_Sent || Net.State()!=NETSTATE_ONLINE)continue;
		Peer.m_Sent=true;
		SendInfo(s);
		Net.Update();
		SendReady(s);
		CNetMsg_Cl_StartInfo Info{};
		char aName[MAX_NAME_LENGTH];
		str_format(aName,sizeof(aName),"%d-%s",s,DummyName());
		Info.m_pName=aName;
		Info.m_pClan=g_Config.m_ClDummyClan;
		Info.m_Country=g_Config.m_ClDummyCountry;
		Info.m_pSkin=g_Config.m_ClDummySkin;
		Info.m_UseCustomColor=g_Config.m_ClDummyUseCustomColor;
		Info.m_ColorBody=g_Config.m_ClDummyColorBody;
		Info.m_ColorFeet=g_Config.m_ClDummyColorFeet;
		SendPackMsg(s,&Info,MSGFLAG_VITAL);
		SendEnterGame(s);
	}

	''')
    after(c,'ProcessServerPacket(&Packet, Conn, g_Config.m_ClDummy ^ Conn);\n\t\t\t}', '''
			else if(Conn<LEGION_SLOTS && m_aPeers[Conn].m_Open)
				ProcessServerPacket(&Packet,Conn,true);''')
    # Never let an auxiliary stream change the active map, RCON, timing, UI or game messages.
    before(c,'if(Sys)\n\t{\n\t\t// system message', '''if(Conn>=2 && (!Sys || (Msg!=NETMSG_SNAP && Msg!=NETMSG_SNAPSINGLE &&
		Msg!=NETMSG_SNAPEMPTY && Msg!=NETMSG_PING && Msg!=NETMSG_PINGEX)))return;

	''')
    before(c,'// add new\n\t\t\t\t\tm_aSnapshotStorage[Conn].Add', '''if(Conn>=2)
					{
						const CSnapshot *pSnap=AltSnapBuffer.AsSnapshot();
						int Local=-1;
						for(int j=0;j<pSnap->NumItems();++j)
						{
							if(pSnap->GetItemType(j)!=NETOBJTYPE_PLAYERINFO || pSnap->GetItemSize(j)!=sizeof(CNetObj_PlayerInfo))continue;
							const auto *pInfo=reinterpret_cast<const CNetObj_PlayerInfo *>(pSnap->GetItem(j)->Data());
							if(pInfo->m_Local && pInfo->m_ClientId>=0 && pInfo->m_ClientId<MAX_CLIENTS)
								Local=pInfo->m_ClientId;
						}
						m_aPeers[Conn].m_Id=Local;
					}
					''')
    before(c,'// adjust game time\n\t\t\t\t\tif(m_aReceivedSnapshots[Conn] > 2)', '''if(Conn>=2 && m_aReceivedSnapshots[Conn]>2)
					{
						m_aapSnapshots[Conn][SNAP_PREV]=m_aapSnapshots[Conn][SNAP_CURRENT];
						m_aapSnapshots[Conn][SNAP_CURRENT]=m_aSnapshotStorage[Conn].m_pLast;
						m_aPrevGameTick[Conn]=m_aCurGameTick[Conn];
						m_aCurGameTick[Conn]=GameTick;
					}
					''')
    replace(c,'if(m_aReceivedSnapshots[Conn] > GameTickSpeed() &&','if(Conn<2 && m_aReceivedSnapshots[Conn] > GameTickSpeed() &&')
    replace(c,'''for(int Dummy = 0; Dummy < NUM_DUMMIES; Dummy++)
	{
		if(!DummyConnected() && Dummy != 0)
		{
			break;
		}
		int i = g_Config.m_ClDummy ^ Dummy;
		int Size = GameClient()->OnSnapInput(m_aInputs[i][m_aCurrentInput[i]].m_aData, Dummy, Force);''','''for(int Dummy=0;Dummy<LEGION_SLOTS;++Dummy)
	{
		if(Dummy==1 && !DummyConnected())continue;
		const int i=Dummy<2?(g_Config.m_ClDummy ^ Dummy):Dummy;
		if(i>=2 && (!m_aPeers[i].m_Sent || m_aReceivedSnapshots[i]<1))continue;
		auto *pOut=m_aInputs[i][m_aCurrentInput[i]].m_aData;
		int Size=i<2?GameClient()->OnSnapInput(pOut,Dummy!=0,Force):GameClient()->LegionSnap(i,pOut);''')
    # Admission and pruning must agree: a visible owned solo tee needs its
    # own prediction, without changing collision rules for that or any tee.
    before(gc,'void CGameClient::OnPredict()','''bool CGameClient::LegionPredictSolo(int Id) const
{
	const int Local=m_Snap.m_LocalClientId;
	if(Id<0 || Id>=MAX_CLIENTS || Local<0 || Local>=MAX_CLIENTS ||
		!m_Snap.m_aCharacters[Id].m_Active || m_Teams.Team(Id)!=m_Teams.Team(Local) ||
		!(m_aClients[Id].m_Solo || m_aClients[Local].m_Solo))return false;
	if(Id==m_aLocalIds[0] || (Client()->DummyConnected() && Id==m_aLocalIds[1]))return true;
	for(int s=2;s<IClient::LEGION_SLOTS;++s)
		if(Id==Client()->LegionId(s))return true;
	return false;
}

''')
    replace(gc, '|| IsOtherTeam(i))\n\t\t\t\tpChar->Destroy();',
        '|| (IsOtherTeam(i) && !LegionPredictSolo(i)))\n\t\t\t\tpChar->Destroy();')
    sig='CNetObj_DDNetCharacter *pExtended, int GameTeam, bool IsLocal)'
    replace('src/game/client/prediction/gameworld.h',sig+';',sig[:-1]+', bool KeepVisibleSolo);')
    replace('src/game/client/prediction/gameworld.cpp',sig+'\n{\n\tif(IsLocalTeam(ObjId))',
        sig[:-1]+', bool KeepVisibleSolo)\n{\n\tif(KeepVisibleSolo || IsLocalTeam(ObjId))')
    replace(gc, 'GameTeam, IsLocal);', 'GameTeam, IsLocal, LegionPredictSolo(i));')
    after(gc, 'bool IsLocal = (i == m_Snap.m_LocalClientId || (PredictDummy() && i == m_aLocalIds[!g_Config.m_ClDummy]));',
          '''
			for(int s=2;s<IClient::LEGION_SLOTS;++s)IsLocal|=i==Client()->LegionId(s);''')
    before(gc,'if(!g_Config.m_ClAntiPingPreInput)\n\t\treturn;', '''for(int s=2;s<IClient::LEGION_SLOTS;++s)
	{
		const int Id=Client()->LegionId(s);
		if(Id<0)continue;
		auto *pChar=GameWorld.GetCharacterById(Id);
		auto *pInput=reinterpret_cast<CNetObj_PlayerInput *>(Client()->LegionInput(Tick,s));
		if(!pChar || !pInput)continue;
		pChar->m_IsLocal=true;
		if(Direct)pChar->OnDirectInput(pInput);
		else pChar->OnPredictedInput(pInput);
	}
	''')
    before(gc,'const CNetMsg_Sv_PreInput PreInput = m_aClients[ClientId]', '''bool Own=false;
			for(int s=2;s<IClient::LEGION_SLOTS;++s)Own|=Client()->LegionId(s)==ClientId;
			if(Own)continue;
			''')

    before(api,'virtual int LegionId(', 'virtual bool LegionOpen(int) const { return false; }\n\t')
    before(h,'int LegionId(', 'bool LegionOpen(int s) const override { return s>=2 && s<LEGION_SLOTS && m_aPeers[s].m_Open; }\n\t')
    camera='src/game/client/components/camera.cpp'
    anchor='m_Center = GameClient()->m_LocalCharacterPos + m_aDyncamCurrentCameraOffset[g_Config.m_ClDummy];'
    replace(camera,anchor,'''{
			const int Id=Client()->LegionId(GameClient()->m_LegionView);
			if(Id>=0 && GameClient()->m_Snap.m_aCharacters[Id].m_Active)
				m_Center=GameClient()->m_aClients[Id].m_RenderPos;
			else
				'''+anchor+'''
		}''')
    # A broken auxiliary snapshot must not increment the native CRC failure counter.
    begin='else if(Msg == NETMSG_SNAP || Msg == NETMSG_SNAPSINGLE || Msg == NETMSG_SNAPEMPTY)\n\t\t{'
    end='else if(Conn == CONN_MAIN && Msg == NETMSG_RCONTYPE)'
    source=get(c)
    start=source.index(begin)
    stop=source.index(end,start)
    old=source[start:stop]
    assert old.count('m_SnapCrcErrors')>0
    new=old.replace('m_SnapCrcErrors','CrcErrors').replace(begin,begin+'\n\t\t\tint &CrcErrors=Conn>=2?m_aPeers[Conn].m_CrcErrors:m_SnapCrcErrors;',1)
    replace(c,old,new)
    for graph in ('m_aInputtimeMarginGraphs','m_aGametimeMarginGraphs'):
        replace(c,graph+'{{128, 2, true}, {128, 2, true}}',
                graph+'{'+', '.join(['{128, 2, true}']*4)+'}')
