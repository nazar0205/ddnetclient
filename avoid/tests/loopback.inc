// Injected by fixture.py in the headless test checkout only.
if(std::getenv("AVOID_LOCAL_TEST") && Client()->State()==IClient::STATE_ONLINE)
{
	static int Phase=0;
	static int64_t Started=time_get();
	const int64_t Now=time_get();
	const double Seconds=(Now-Started)/(double)time_freq();
	auto Advance=[&](){
		log_info("test","LOOPBACK phase=%d slots=%d,%d,%d,%d selected=%d view=%d",
			Phase,m_aLocalIds[0],m_aLocalIds[1],Client()->LegionId(2),Client()->LegionId(3),g_Config.m_ClDummy,m_LegionView);
		Started=Now;
		++Phase;
	};
	auto Check=[&](bool Ok,const char *pWhat){
		if(!Ok)
		{
			log_error("test","LOOPBACK FAIL phase=%d check=%s slots=%d,%d,%d,%d",
				Phase,pWhat,m_aLocalIds[0],m_aLocalIds[1],Client()->LegionId(2),Client()->LegionId(3));
			Client()->Quit();
			Phase=99;
		}
		return Ok;
	};
	if(Phase<99 && Check(Seconds<20.0,"timeout"))
	{
		if(Phase==0 && Seconds>0.8 && m_aLocalIds[0]>=0)
		{
			Advance();
			Console()->ExecuteLine("dummy_connect",IConsole::CLIENT_ID_UNSPECIFIED);
		}
		else if(Phase==1 && Seconds>5.5 && Client()->DummyConnected() && m_aLocalIds[1]>=0)
		{
			Advance();
			Console()->ExecuteLine("legion_connect 2",IConsole::CLIENT_ID_UNSPECIFIED);
		}
		else if(Phase==2 && Seconds>5.5 && Client()->LegionId(2)>=0)
		{
			Advance();
			Console()->ExecuteLine("legion_connect 3",IConsole::CLIENT_ID_UNSPECIFIED);
		}
		else if(Phase==3 && Seconds>1.0 && Client()->LegionId(3)>=0)
		{
			bool Seen[MAX_CLIENTS]{};
			const int aIds[]={m_aLocalIds[0],m_aLocalIds[1],Client()->LegionId(2),Client()->LegionId(3)};
			for(int Id:aIds)
			{
				if(!Check(Id>=0 && Id<MAX_CLIENTS && !Seen[Id],"distinct connected IDs"))return;
				const auto *pSource=m_GameWorld.GetCharacterById(Id);
				const auto *pPredicted=m_PredictedWorld.GetCharacterById(Id);
				log_info("test","LOOPBACK id=%d active=%d solo=%d source=%d predicted=%d",Id,(int)m_Snap.m_aCharacters[Id].m_Active,
					(int)m_aClients[Id].m_Solo,pSource?1:0,pPredicted?1:0);
				if(!Check(pSource && pPredicted,"distinct predicted IDs"))return;
				Seen[Id]=true;
			}
			int SoloPairs=0;
			for(int A:aIds)
				for(int B:aIds)
					if(A!=B && (m_aClients[A].m_Solo || m_aClients[B].m_Solo))
					{
						if(!Check(!m_GameWorld.GetCharacterById(A)->CanCollide(B) &&
							!m_PredictedWorld.GetCharacterById(A)->CanCollide(B),"solo tees remain isolated"))return;
						++SoloPairs;
					}
			if(!Check(SoloPairs>0,"fixture exercises solo isolation"))return;
			log_info("test","LOOPBACK solo isolated pairs=%d",SoloPairs);
			g_Config.m_ClLegionDistance2=321;
			g_Config.m_ClAvoidHookAimFov=71;
			g_Config.m_ClAvoidMainMode=2;
			g_Config.m_ClAvoidDummyMode=2;
			g_Config.m_ClLegionMode2=1;
			g_Config.m_ClLegionMode3=3;
			Advance();
		}
		else if(Phase>=4 && Phase<=8 && Seconds>0.8)
		{
			for(int s=0;s<4;++s)
			{
				const auto &Bot=s==0?m_MainAI:s==1?m_DummyAI:m_aExtraAI[s-2];
				if(!Check(Bot.Owned() && m_aLegionOwned[s] && LegionMode(s) && Client()->LegionInput(Client()->PredGameTick(g_Config.m_ClDummy),s),"AI/wire ownership"))return;
			}
			if(Phase>4)
			{
				if(!Check((m_LegionView>=2?m_LegionView:g_Config.m_ClDummy)==Phase-5,"view"))return;
				const int Hold=g_Config.m_ClAvoidAirHold;
				g_Config.m_ClAvoidAirHold=1;
				const bool KeptControls=LegionSelect(Phase-5) && g_Config.m_ClAvoidAirHold==1;
				g_Config.m_ClAvoidAirHold=Hold;
				if(!Check(KeptControls,"same-slot selection preserves controls"))return;
			}
			if(Phase==8)Console()->ExecuteLine("legion_stop",IConsole::CLIENT_ID_UNSPECIFIED);
			else if(!Check(LegionSelect(Phase-4),"switch"))return;
			Advance();
		}
		else if(Phase==9 && Seconds>0.6)
		{
			for(int s=0;s<4;++s)
			{
				const auto *pLast=reinterpret_cast<const CNetObj_PlayerInput *>(Client()->LegionInput(Client()->PredGameTick(g_Config.m_ClDummy),s));
				if(!Check(!m_aLegionOwned[s] && !m_aLegionRelease[s] && !LegionMode(s) && pLast &&
					!pLast->m_Hook && !pLast->m_Direction && !pLast->m_Jump && !(pLast->m_Fire&1),"neutral stop"))return;
			}
			Advance();
			Console()->ExecuteLine("legion_disconnect 3",IConsole::CLIENT_ID_UNSPECIFIED);
		}
		else if(Phase==10 && Seconds>0.5)
		{
			if(!Check(m_LegionView==0 && Client()->LegionId(3)<0 && Client()->LegionId(2)>=0 && Client()->DummyConnected(),"isolated disconnect"))return;
			Advance();
			Console()->ExecuteLine("legion_disconnect 2",IConsole::CLIENT_ID_UNSPECIFIED);
			Client()->DummyDisconnect(nullptr);
		}
		else if(Phase==11 && Seconds>0.6)
		{
			if(!Check(m_aLocalIds[0]>=0 && !Client()->DummyConnected() && !Client()->LegionOpen(2) && !Client()->LegionOpen(3),"drop peers"))return;
			Advance();
			log_info("test","LOOPBACK PASS four slots, camera switches, neutral stop, disconnect");
			Client()->Quit();
			Phase=99;
		}
	}
}
