// Fixed, mirrored scenarios. Rescue must happen before passive thaw and
// survive 15 more ticks. Every outcome comes from the live prediction world.
static void TacticsLab()
{
#include "defaults.h"
	AvoidFixture(16).VerifyRisk<CAvoid>();
	// Compare thaw on dry ground and immediate re-freeze on a strip.
	// Verify both the selection and the actual escape after thaw.
	int anticipated=0,escaped=0,refreshed=0,accurate=0;
	for(bool strip:{false,true})
	for(int trial=0;trial<12;++trial)
	{
		AvoidFixture f(16);
		if(strip)f.Column(17,TILE_FREEZE);
		const int side=trial%2?1:-1;
		auto *p=f.Spawn(2,560+side*(4+trial/2),561,0,0);
		f.Spawn(1,704,561,0,0);
		auto core=p->GetCore();
		core.m_FreezeStart=f.w.GameTick()-5;
		p->SetCore(core);
		p->m_FreezeTime=3+trial/2;
		auto input=f.manual;
		input.m_Direction=side;
		p->OnPredictedInput(&input);
		anticipated+=CDummyAI::Select(f.w,1,0,dummy_ai::Aggressive,{},800)==(strip?-1:2);
		const auto predicted=f.ThawForecast<CDummyAI>(*p,10);
		for(int t=0;t<14;++t)
		{
			++f.w.m_GameTick;
			p->OnPredictedInput(&input);
			f.w.Tick();
			if(!strip && t==9)accurate+=distance(predicted,p->GetPos())<2.f;
		}
		if(strip)refreshed+=p->m_FreezeTime>100;
		else escaped+=!p->m_FreezeTime && (p->GetPos().x-core.m_Pos.x)*side>12.f;
	}
	std::printf("TACTIC thaw n=24 selection=%d escaped=%d refreshed=%d accurate10=%d/12\n",anticipated,escaped,refreshed,accurate);
	Require(escaped==12 && refreshed==12 && anticipated==24,"actual unfreeze followed by exit");
	// Both routes begin behind a wall. Hold the actors stationary to isolate
	// reassignment from the movement planner and repeated input callbacks.
	int relief=0;
	for(int trial=0;trial<8;++trial)
	{
		AvoidFixture f(16);
		f.w.GetCharacterById(0)->m_FreezeTime=120;
		f.Spawn(1,488+trial*4,561,0,0);
		f.Spawn(2,680,561,0,0);
		f.Column(13,TILE_SOLID);
		const dummy_ai::Roster ids{0,1,2,-1};
		CDummyAI::Squad squad;
		std::array<bool,MAX_CLIENTS> allies{};
		allies[0]=allies[1]=allies[2]=true;
		for(int t=0;t<32;++t)
		{
			const auto jobs=CDummyAI::AssignRescue(f.w,squad,ids,6,allies);
			Require((jobs[1]==0)+(jobs[2]==0)==1,"one active rescue lane");
			Require(jobs==CDummyAI::AssignRescue(f.w,squad,ids,6,allies),"stable same tick assignments");
			if(t==0)Require(jobs[1]==0,"nearest blocked rescuer first");
			if(t==31)relief+=jobs[2]==0;
			++f.w.m_GameTick;
		}
	}
	std::printf("TACTIC handoff n=8 relief=%d\n",relief);
	// Observe real freeze flags across the entire window, including a
	// temporary timer on dry ground that must never produce a success.
	for(int type:std::array<int,4>{TILE_FREEZE,TILE_DFREEZE,TILE_LFREEZE,0})
	{
		int held=0,correct=0;
		for(int trial=0;trial<8;++trial)
		{
			AvoidFixture f(16);
			auto *p=f.Spawn(2,560,561,0,0);
			f.Spawn(1,704,561,0,0);
			auto *layer=trial%2?f.front:f.tiles;
			layer[17*f.W+17].m_Index=type;
			if(!type)p->m_FreezeTime=3+trial*9;
			dummy_ai::FreezeWatch watch;
			std::array<bool,MAX_CLIENTS> allies{};
			for(int t=0;t<181;++t)
			{
				++f.w.m_GameTick;
				f.w.Tick();
				const auto *c=p->Core();
				const bool active=type==TILE_DFREEZE?c->m_DeepFrozen:type==TILE_LFREEZE?c->m_LiveFrozen:p->m_FreezeTime>0;
				held+=watch.Observe(f.w.GameTick(),active);
				if(t==2)correct+=CDummyAI::Select(f.w,1,0,dummy_ai::Aggressive,allies,800)==(type?-1:2);
			}
		}
		std::printf("TACTIC freeze%d n=8 classification=%d held180=%d\n",type,correct,held);
		Require(held==(type?8:0) && correct==8,"freeze classification, timer and 180 distinct ticks");
	}
	const char *names[]={"shelf","pit","highWall","upper","pull","rush","deepPit"};
	for(int layout=0;layout<7;++layout)
	{
		int wins=0,lost=0,touched=0,hits=0,stuck=0,extracted=0;
		for(int trial=0;trial<16;++trial)
		{
			const int side=trial%2?1:-1,k=trial/2,id=1+trial%4;
			const bool rescue=layout<4 || layout==6;
			AvoidFixture f(16);
			f.hammer=true;
			auto *ally=f.w.GetCharacterById(0);
			auto core=ally->GetCore();
			core.m_Pos=vec2(rescue?496:96,layout==3?401:561);
			ally->SetCore(core);
			ally->m_Pos=core.m_Pos;
			if(rescue)ally->m_FreezeTime=145;
			if(layout<=1 || layout==6)
			{
				for(int j=-14;j<=3+k%3;++j)f.tiles[12*f.W+15+side*j].m_Index=TILE_SOLID;
				if(layout==6)
					for(int j=-3;j<=3;++j)for(int y=15;y<=17;++y)f.tiles[y*f.W+15+j].m_Index=TILE_FREEZE;
				if(layout==1)
					for(int j=-1;j<=1;++j)f.tiles[17*f.W+15+j].m_Index=TILE_FREEZE;
			}
			if(layout==2)
				for(int y=10-k%3;y<18;++y)f.tiles[y*f.W+15+side*3].m_Index=TILE_SOLID;
			if(layout==3)
				for(int j=-4;j<=2;++j)f.tiles[13*f.W+15+side*j].m_Index=TILE_SOLID;
			if(layout==4)f.Column(15,TILE_FREEZE);
			if(layout==5){f.Row(15,TILE_FREEZE);f.Row(14,TILE_SOLID);}
			const int x=496+side*((layout<2 || layout==6)?k*7-32:layout<4?195+k*6:layout==4?38+k*5:64);
			auto *bot=f.Spawn(id,x,(layout<2 || layout==6)?369:561,0,0);
			auto *peer=rescue?ally:f.Spawn(6,layout==4?496-side*96:x+side*(90+k*6),561,layout==5?-side*(9+k):0,0);
			f.w.m_AvoidTargetId=f.w.m_LocalClientId=id;
			f.w.m_AvoidStrikeTarget=peer->GetCid();
			bot->m_IsLocal=true;
			CDummyAI ai;
			std::array<bool,MAX_CLIENTS> allies{};
			allies[0]=true;
			CNetObj_PlayerInput input{},enemy=f.manual;
			int safe=0,idle=0;
			bool contact=false,jam=false,pulled=false;
			vec2 anchor=bot->GetPos();
			for(int t=0;t<(rescue?135:60);++t)
			{
				input=ai.Step(f.w,id,0,rescue?dummy_ai::Guardian:dummy_ai::Aggressive,allies,input,0.016f,nullptr,false,850);
				const auto aim=bot->GetPos()-peer->GetPos();
				enemy.m_TargetX=int(aim.x*10);
				enemy.m_TargetY=int(aim.y*10);
				enemy.m_Hook=layout==4 && t%26<22;
				if(layout==5)
				{
					enemy.m_Direction=aim.x>0?1:-1;
					if(t%5==2)enemy.m_Fire=(enemy.m_Fire+2)&INPUT_STATE_MASK;
				}
				f.w.m_AvoidStrikeConnected=f.w.m_AvoidHammerHit=false;
				bot->OnDirectInput(&input);
				if(!rescue)peer->OnDirectInput(&enemy);
				++f.w.m_GameTick;
				bot->OnPredictedInput(&input);
				if(!rescue)peer->OnPredictedInput(&enemy);
				f.w.Tick();
				hits+=f.w.m_AvoidHammerHit;
				contact|=bot->Core()->HookedPlayer()==peer->GetCid() || f.w.m_AvoidStrikeConnected;
				pulled|=peer->Core()->HookedPlayer()==id;
				if(std::getenv("TRACE_TACTICS") && trial==std::atoi(std::getenv("TRACE_TACTICS")) && t%3==0)
					std::printf("%s %d %.0f %.0f v%.1f d%d j%d h%d held%d peer%.0f %.0f %s\n",names[layout],t,bot->GetPos().x,bot->GetPos().y,bot->Core()->m_Vel.x,input.m_Direction,input.m_Jump,input.m_Hook,bot->Core()->HookedPlayer(),peer->GetPos().x,peer->GetPos().y,ai.Status());
				if(bot->m_FreezeTime){++lost;break;}
				if(rescue)
				{
					if(distance(anchor,bot->GetPos())>12.f || bot->Core()->HookedPlayer()==0){anchor=bot->GetPos();idle=0;}
					else jam|=++idle>=20;
					safe=ally->m_FreezeTime?0:safe+1;
					if(safe>=15 && contact){++wins;break;}
				}
			}
			if(!rescue && !bot->m_FreezeTime && peer->m_FreezeTime)++wins;
			touched+=contact;
			extracted+=pulled;
			stuck+=jam;
		}
		std::printf("TACTIC %s n=16 win=%d freeze=%d contact=%d taken=%d pulled=%d stuck=%d\n",names[layout],wins,lost,touched,hits,extracted,stuck);
	}
}
