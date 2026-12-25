// Independent offline worlds. The controller does not receive the generator,
// scenario number, seed, delay or future opponent inputs.
static void ValidationLab()
{
#include "defaults.h"
	using Clock=std::chrono::steady_clock;
	const int pass=std::getenv("PASS")?std::clamp(std::atoi(std::getenv("PASS")),1,10000):1;
	const char *names[]={"jump","hook","run","hammer","duel","ceiling","floor","crossfire"};
	if(!std::getenv("LEGION_TEAM_ONLY"))
	for(int mode=0;mode<8;++mode)
	for(int ms:{0,50,100,150})
	{
		unsigned rng=0x5cd1b343u+pass*129973u+mode*48271u;
		auto draw=[&](unsigned n){rng=rng*1664525u+1013904223u;return int((rng>>8)%n);};
		int safe=0,win=0,hold180=0,hold300=0,hold600=0;
		const int trials=mode<5?50:12;
		for(int j=0;j<trials;++j)
		{
			AvoidFixture f(16);
			f.hammer=true;
			const int side=draw(2)?1:-1;
			const int col=15+draw(3)-1;
			const bool chase=mode<3;
			const int x=col*32+16+side*(chase?-224-draw(42):60+draw(54));
			const int gap=chase?48+draw(139):36+draw(36);
			const int height=5+draw(7),period=13+draw(11),cycle=6+draw(7);
			const int start=draw(5);
			if(mode==6)
			{
				for(int i=-1;i<=1;++i)
				{
					f.tiles[18*f.W+col+i].m_Index=0;
					f.front[19*f.W+col+i].m_Index=TILE_FREEZE;
				}
			}
			else f.Column(col,TILE_FREEZE);
			if(mode==4)f.Column(col+side*(7+draw(2)),TILE_FREEZE);
			if(mode==5)f.Row(15,TILE_FREEZE);
			f.Row(mode==5?14:height,TILE_SOLID);
			const int id=1+j%4;
			auto *p=f.Spawn(id,x,561,draw(7)-3,0);
			auto *q=f.Spawn(6,x+side*gap,561,draw(5)-2,0);
			auto *r=mode==7?f.Spawn(7,x-side*152,561,0,0):nullptr;
			auto owner=f.w.GetCharacterById(0);
			auto core=owner->GetCore();
			core.m_Pos=vec2(64,561);
			owner->SetCore(core);
			owner->m_Pos=core.m_Pos;
			f.w.m_AvoidTargetId=f.w.m_LocalClientId=id;
			f.w.m_AvoidStrikeTarget=6;
			p->m_IsLocal=true;
			CDummyAI ai;
			std::array<bool,MAX_CLIENTS> allies{};
			allies[0]=true;
			auto in=f.manual,b=f.manual,c=f.manual;
			std::array<CNetObj_PlayerInput,80> queue{};
			// A 50 Hz world cannot represent half ticks. Alternate rounding
			// between trials. Measure input latency only, without network I/O.
			const int delay=(ms+10*(j%2))/20;
			for(int t=0;t<(chase?60:75);++t)
			{
				in=ai.Step(f.w,id,0,dummy_ai::Aggressive,allies,in,0.016f);
				queue[t]=in;
				auto sent=t<delay?f.manual:queue[t-delay];
				const auto d=p->GetPos()-q->GetPos();
				b.m_Direction=chase?-side:(d.x>0?1:-1);
				b.m_TargetX=chase?-side*260:int(d.x*10);
				b.m_TargetY=chase?-230:int(d.y*10);
				b.m_Jump=mode==0 && t%period==start;
				b.m_Hook=(mode==1 || mode==4) && (t+start)%period<period-4;
				if(!chase && t%cycle==start)b.m_Fire=(b.m_Fire+2)&INPUT_STATE_MASK;
				if(r)
				{
					const auto ray=p->GetPos()-r->GetPos();
					c.m_TargetX=int(ray.x*10);
					c.m_TargetY=int(ray.y*10);
					c.m_Hook=t%period<period-3;
					r->OnDirectInput(&c);
				}
				p->OnDirectInput(&sent);
				q->OnDirectInput(&b);
				++f.w.m_GameTick;
				p->OnPredictedInput(&sent);
				q->OnPredictedInput(&b);
				if(r)r->OnPredictedInput(&c);
				f.w.Tick();
				if(p->m_FreezeTime)break;
			}
			if(std::getenv("LEGION_INCIDENTS") && (p->m_FreezeTime || !q->m_FreezeTime))
				std::printf("INCIDENT seed=%d mode=%s ms=%d trial=%d slot=%d reason=%s action=%s\n",
					pass,names[mode],ms,j,id,p->m_FreezeTime?"self_freeze":"missed_target",ai.Status());
			safe+=!p->m_FreezeTime;
			if(p->m_FreezeTime || !q->m_FreezeTime)continue;
			++win;
			auto neutral=f.manual;
			neutral.m_Fire=dummy_ai::Fire(p->AvoidFire(),false,INPUT_STATE_MASK);
			for(int t=0;t<=600;++t)
			{
				const int at=f.map.GetPureMapIndex(q->GetPos());
				if(p->m_FreezeTime || q->m_FreezeTime<=0 ||
					(f.map.GetTileIndex(at)!=TILE_FREEZE && f.map.GetFrontTileIndex(at)!=TILE_FREEZE))break;
				hold180+=t==180;
				hold300+=t==300;
				hold600+=t==600;
				if(t==600)break;
				p->OnDirectInput(&neutral);
				++f.w.m_GameTick;
				p->OnPredictedInput(&neutral);
				f.w.Tick();
			}
		}
		std::printf("CHECK %s ms=%d n=%d safe=%d win=%d held180=%d held300=%d held600=%d\n",
			names[mode],ms,trials,safe,win,hold180,hold300,hold600);
	}
	// All outputs are computed before any character receives input. Avoid
	// and HOLD own a separate fifth manual character, using the same ledger.
	for(float frame:{0.008f,0.016f,0.025f})
	{
		AvoidFixture f(16);
		f.Row(7,TILE_SOLID);
		f.hammer=true;
		const dummy_ai::Roster ids{0,1,2,3};
		std::array<bool,MAX_CLIENTS> allies{};
		std::array<CDummyAI,4> bots;
		std::array<CNetObj_PlayerInput,5> inputs{};
		CDummyAI::Squad squad;
		for(int id:ids)
		{
			auto *p=id?f.Spawn(id,336+id*144,561,0,0):f.w.GetCharacterById(id);
			p->SetActiveWeapon(WEAPON_HAMMER);
			p->SetWeaponGot(WEAPON_HAMMER,true);
			p->SetWeaponAmmo(WEAPON_HAMMER,10);
			p->m_IsLocal=true;
			allies[id]=true;
		}
		f.Spawn(4,144,412,0,0);
		allies[4]=true;
		f.Spawn(5,860,561,-4,0);
		f.Column(29,TILE_FREEZE);
		CAiBudget budget;
		CAvoid avoid;
		CAirHold hold;
		g_Config.m_ClAvoid=1;
		std::vector<double> time;
		int duplicate=0,over=0,unsafe=0,saved=0,active[4]{};
#ifdef LEGION_SQUAD_INTENTS
		std::array<int,4> roles{};
		int conflict=0;
#endif
		for(int t=0;t<600;++t)
		{
			const int victim=(t/100+pass)%4;
			if(t%100==0)f.w.GetCharacterById(victim)->m_FreezeTime=95;
			const auto before=Clock::now();
			inputs[4]=f.manual;
			const bool avoided=avoid.Override(f.w,4,inputs[4],0,frame,false,&budget);
			hold.Apply(f.w,4,inputs[4],true,!avoided,0,&budget,frame);
			for(int i=0;i<4;++i)
			{
				const int id=(t+i)%4;
				auto &in=inputs[id];
				const int fire=in.m_Fire;
				in=bots[id].Step(f.w,id,0,dummy_ai::Hybrid,allies,in,frame,&budget,false,
					dummy_ai::Share(frame,4),true,0,&squad,ids,15,id);
				active[id]+=in.m_Direction || in.m_Jump || in.m_Hook || in.m_Fire!=fire;
			}
			const double us=std::chrono::duration<double,std::micro>(Clock::now()-before).count();
			time.push_back(us);
#ifdef LEGION_SQUAD_INTENTS
			for(int id:ids)
			{
				const auto &intent=squad.orders[id];
				if(!intent.Current(id,f.w.GameTick()))continue;
				++roles[int(intent.role)];
				const auto &actual=inputs[id];
				conflict+=actual.m_Direction!=intent.dir || actual.m_Jump!=intent.jump ||
					actual.m_Hook!=intent.hook || actual.m_TargetX!=intent.x || actual.m_TargetY!=intent.y;
			}
#endif
			over+=us>dummy_ai::Share(frame,1)+100;
			for(int i:ids)for(int j=0;j<i;++j)
				duplicate+=squad.jobs[i]>=0 && squad.jobs[i]==squad.jobs[j];
			for(int i=0;i<5;++i)f.w.GetCharacterById(i)->OnDirectInput(&inputs[i]);
			++f.w.m_GameTick;
			for(int i=0;i<5;++i)f.w.GetCharacterById(i)->OnPredictedInput(&inputs[i]);
			f.w.Tick();
			for(int id:ids)unsafe+=id!=victim && f.w.GetCharacterById(id)->m_FreezeTime>0;
			if(t%100==79)saved+=!f.w.GetCharacterById(victim)->m_FreezeTime;
		}
		std::sort(time.begin(),time.end());
		double sum=0;
		for(auto x:time)sum+=x;
		std::printf("LONG frame=%.0f n=600 mean=%.2f p95=%.2f p99=%.2f max=%.2f over=%d duplicate=%d unsafeTicks=%d saved80=%d/6 active=%d,%d,%d,%d\n",
			frame*1000,sum/600,time[569],time[593],time.back(),over,duplicate,unsafe,saved,active[0],active[1],active[2],active[3]);
#ifdef LEGION_SQUAD_INTENTS
		std::printf("ORDERS attack=%d defend=%d rescue=%d support=%d conflict=%d\n",roles[0],roles[1],roles[2],roles[3],conflict);
		Require(!conflict,"published movement differs from outgoing command");
#endif
		Require(!duplicate,"duplicate assignment during squad validation");
	}
	if(std::getenv("LEGION_TEAM_ONLY"))return;
	// Disturb a captured height after the first plan. Use the same input
	// ownership order as controls.cpp, including a manual hook cancellation.
	for(int layout=0;layout<4;++layout)
	{
		unsigned rng=123007u*pass+887u*layout;
		auto draw=[&](unsigned n){rng=rng*1664525u+1013904223u;return int((rng>>7)%n);};
		int safe=0,near=0,xy=0,overrides=0,manual=0;
		double loss=0;
		for(int j=0;j<50;++j)
		{
			AvoidFixture f(16);
			const int side=draw(2)?1:-1;
			const int roof=4+draw(4);
			f.Row(roof,TILE_SOLID);
			if(layout==1)f.Column(12+side*2,TILE_SOLID);
			if(layout==3)f.Column(12+side*3,TILE_FREEZE);
			auto *p=f.w.GetCharacterById(0);
			auto core=p->GetCore();
			const vec2 goal(400.f,(roof+1)*32.f+(layout==2?24.f+draw(26):96.f+draw(87)));
			core.m_Pos=goal;
			core.m_Vel=vec2(draw(7)-3,draw(5)-2);
			p->SetCore(core);
			p->m_Pos=goal;
			const int pulse=6+draw(7);
			const vec2 impulse(side*(5+draw(6)),draw(11)-5);
			CAvoid avoid;
			CAirHold hold;
			CAiBudget budget;
			g_Config.m_ClAvoid=1;
			for(int t=0;t<42;++t)
			{
				if(t==pulse)p->AddVelocity(impulse);
				auto in=f.manual;
				const bool applied=avoid.Override(f.w,0,in,0,0.016f,false,&budget);
				overrides+=applied;
				hold.Apply(f.w,0,in,true,!applied,0,&budget);
				p->OnDirectInput(&in);
				++f.w.m_GameTick;
				p->OnPredictedInput(&in);
				f.w.Tick();
				if(p->m_FreezeTime)break;
			}
			const float drift=std::abs(p->GetPos().y-goal.y);
			loss+=drift;
			safe+=!p->m_FreezeTime;
			near+=!p->m_FreezeTime && drift<=16.f;
			xy+=!p->m_FreezeTime && distance(p->GetPos(),goal)<=16.f;
			auto in=f.manual;
			in.m_Hook=1;
			in.m_TargetX=side*277;
			const auto before=in;
			hold.Apply(f.w,0,in,false,true,0,&budget);
			manual+=std::memcmp(&before,&in,sizeof(in))==0;
		}
		std::printf("DISTURB layout=%d n=50 safe=%d y16=%d xy16=%d meanY=%.2f avoidTicks=%d manual=%d\n",
			layout,safe,near,xy,loss/50,overrides,manual);
		Require(manual==50,"disabled hold changed manual input");
	}
}
