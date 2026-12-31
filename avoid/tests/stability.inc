// Offline only. Exogenous impulses precede the decision. No future inputs,
// geometry labels or seed are visible to the controller.
static void StabilityLab()
{
#include "defaults.h"
	g_Config.m_ClAvoid=1;
	if(const char *profile=std::getenv("AVOID_PROFILE"))g_Config.m_ClAvoidMode=std::clamp(std::atoi(profile),0,4);
	using Clock=std::chrono::steady_clock;
	const int seed=std::getenv("PASS")?std::atoi(std::getenv("PASS")):1;
	const char *names[]={"swing","release","ceiling","side","speed","narrow","edge","push","repeat","combined","false","random","legion","hold","endurance"};
	const bool endurance=std::getenv("ENDURANCE");
	for(int mode=endurance?14:0;mode<=(endurance?14:13);++mode)
	{
		if(std::getenv("ONLY") && mode!=std::atoi(std::getenv("ONLY")))continue;
		const int runs=endurance?1:std::getenv("SAMPLE")?std::atoi(std::getenv("SAMPLE")):1000;
		std::vector<double> time;
		int lost=0,changed=0,errors=0,active=0,checked=0;
		int attempts[5]{},losses[5]{};
		unsigned rng=seed*713117u+mode*7789u;
		auto draw=[&](int n){rng=rng*1664525u+1013904223u;return int((rng>>8)%n);};
		for(int j=0;j<runs;++j)
		{
			AvoidFixture f(16);
			const int side=j%2?1:-1;
			const bool bot=mode==12 || (mode>=7 && mode<=9 && j%5);
			const int id=mode==12?1+j%4:bot?j%5:0;
			++attempts[id];
			const int role=1+(j/5)%3;
			const bool swing=mode<2 || mode==12;
			const int x=496+side*draw(32), y=swing?365+draw(59):mode==2?420:mode==4?310:mode==13?380:561;
			if(!id)delete f.w.GetCharacterById(0);
			auto *p=f.Spawn(id,x,y,0,0);
			if(id)
			{
				delete f.w.GetCharacterById(0);
				f.Spawn(0,496-side*320,561,0,0);
				if(role!=dummy_ai::Guardian)f.Spawn(6,496+side*321,561,0,0);
			}
			f.w.m_AvoidTargetId=f.w.m_LocalClientId=id;p->m_IsLocal=true;
			auto k=p->GetCore();
			k.m_Pos=vec2(x,y);
			k.m_Vel=vec2(side*(3+draw(10)),0);
			if(swing)
			{
				f.Row(6,TILE_SOLID);
				for(int i=10;i<=20;++i)f.tiles[15*f.W+i].m_Index=TILE_FREEZE;
				k.m_HookState=HOOK_GRABBED;k.m_HookPos=vec2(x+side*(draw(201)-100),224);
				k.m_Vel.y=draw(15)-5;
				if(bot)
				{
					k.m_Vel.y+=draw(8);
					if(std::getenv("EXHAUSTED"))
					{
						k.m_Jumped=3;k.m_JumpedTotal=2;
						k.m_Vel.x*=1.5f;
						k.m_HookPos.x+=side*(draw(181)-90);
					}
					if(j%3==0)f.Row(8,TILE_FREEZE);
					if(j%3==1)f.Column(15+side*(3+draw(3)),TILE_FREEZE);
				}
			}
			if(mode==2){f.Row(10,TILE_FREEZE);k.m_Vel.y=-7-draw(9);}
			if(mode==4){f.Row(15,TILE_FREEZE);f.Row(4,TILE_SOLID);k.m_Vel.y=10+draw(16);}
			if(mode==5){f.Row(15,TILE_FREEZE);f.Column(15+side*4,TILE_FREEZE);}
			if(mode==3 || mode==6 || mode==11)
			{
				f.Column(15+side*(mode==6?2:3+draw(4)),TILE_FREEZE);
				if(mode==11){f.Row(6+draw(8),TILE_SOLID);f.Column(15-side*(3+draw(4)),TILE_FREEZE);}
			}
			if(mode>=7 && mode<=9)
			{
				k.m_Vel=vec2(0,0);
				if(j%3==0)f.Column(15+side*2,TILE_FREEZE);
				else if(j%3==1)f.Row(14,TILE_FREEZE);
				else {f.tiles[18*f.W+15+side].m_Index=0;f.front[19*f.W+15+side].m_Index=TILE_FREEZE;}
			}
			if(mode==13){f.Row(6,TILE_SOLID);f.Row(15,TILE_FREEZE);}
			if(endurance){f.Column(6,TILE_FREEZE);f.Column(24,TILE_FREEZE);f.Row(8,TILE_SOLID);}
			p->SetCore(k);p->m_Pos=k.m_Pos;
			CAvoid avoid;CAirHold hold;CDummyAI ai;
			std::array<bool,MAX_CLIENTS> allies{};allies[0]=true;
			auto input=f.manual;
			const int release=draw(9),force=4+draw(10);
			// Sweep 3..10 ticks without advancing the map/force RNG.
			const int cadence=std::getenv("VARY_IMPACTS")?3+(j*5+j/8)%8:6;
			bool intervention=false;
			CGameWorld before,alternative;
			for(int t=0;t<(endurance?1000000:32);++t)
			{
				if(mode>=7 && mode<=10 && (t==2 || ((mode==8 || mode==9) && t%cadence==2)))
					p->AddVelocity(vec2(side*force,j%3==1 || mode==9?-force:0));
				if(endurance && t%67==0)p->AddVelocity(vec2(draw(31)-15,-draw(9)));
				if(!bot)
				{
					input=f.manual;
					input.m_Direction=endurance?((t/47)%2?1:-1):mode<2 || mode==3 || mode==5 || mode==6 || mode==11?side:0;
					input.m_Hook=mode==0 || (mode==1 && t<release) || (endurance && t%97<13);
					input.m_TargetX=side*50;input.m_TargetY=-250;
				}
				const auto start=Clock::now();
				if(bot)input=ai.Step(f.w,id,0,role,allies,input,0.016f,nullptr,false,850);
				else
				{
					bool applied=avoid.Override(f.w,id,input);
					intervention|=applied;
					if(mode==13)hold.Apply(f.w,id,input,true,!applied,0,nullptr,0.016f);
				}
				time.push_back(std::chrono::duration<double,std::micro>(Clock::now()-start).count());
				if(std::getenv("TRACE_FLIGHT") && j==std::atoi(std::getenv("TRACE_FLIGHT")))
					std::printf("FLIGHT %d x%.0f y%.0f vx%.1f vy%.1f rope%d jumps%d dir%d hook%d %s\n",t,p->GetPos().x,p->GetPos().y,p->Core()->m_Vel.x,p->Core()->m_Vel.y,p->Core()->m_HookState,p->Core()->m_Jumped,input.m_Direction,input.m_Hook,ai.Status());
				active+=input.m_Hook || input.m_Direction || input.m_Jump;
				before.CopyWorldAvoid(&f.w);
				p->OnDirectInput(&input);++f.w.m_GameTick;p->OnPredictedInput(&input);f.w.Tick();
				bool mismatch=false;
				if(bot || mode==13)
				{
					// Compare actual execution against an independent one-step
					// copy, including the final controller's input ownership.
					alternative.CopyWorldAvoid(&before);
					auto *a=alternative.GetCharacterById(id);
					a->OnDirectInput(&input);++alternative.m_GameTick;
					a->OnPredictedInput(&input);alternative.Tick();
					++checked;
					mismatch=distance(a->GetPos(),p->GetPos())>0.01f ||
						distance(a->Core()->m_Vel,p->Core()->m_Vel)>0.01f;
				}
				else mismatch=f.Mismatch(avoid,*p,checked);
				if(mismatch)
				{
					++errors;std::printf("MISMATCH %s %d %d\n",names[mode],j,t);
				}
				if(p->m_FreezeTime || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen || p->GameLayerClipped(p->GetPos()))
				{
					++lost;++losses[id];
					// Conservative certificate for the *last tick* only. With
					// a non-idle hook no fresh aim can launch this tick. Cover
					// both hook and jump bits and all directions, keeping fire.
					bool escape=false;
					auto *prior=before.GetCharacterById(id);
					const bool fixed=prior && prior->Core()->m_HookState!=HOOK_IDLE;
					for(int mask=0;mask<12 && !escape;++mask)
					{
						alternative.CopyWorldAvoid(&before);
						auto *a=alternative.GetCharacterById(id);
						if(!a)break;
						auto in=input;
						in.m_Direction=mask%3-1;in.m_Hook=(mask/3)%2;in.m_Jump=mask/6;
						a->OnDirectInput(&in);++alternative.m_GameTick;
						a->OnPredictedInput(&in);alternative.Tick();
						escape=!a->m_FreezeTime && !a->Core()->m_DeepFrozen && !a->Core()->m_LiveFrozen &&
							!a->GameLayerClipped(a->GetPos());
					}
					std::printf("FINAL %s ",escape?"avoidable":fixed?"forced":"unknown");
					std::printf("LOSS %s trial=%d tick=%d slot=%d role=%d x=%.0f y=%.0f vx=%.2f vy=%.2f hook=%d action=%s\n",names[mode],j,t,id,role,p->GetPos().x,p->GetPos().y,p->Core()->m_Vel.x,p->Core()->m_Vel.y,input.m_Hook,bot?ai.Status():avoid.Status());
					if(!endurance)break;
					delete p;p=f.Spawn(id,x,y,0,0);p->SetCore(k);avoid.Reset();
				}
				if(endurance && (t==9999 || t==99999 || t==999999))
					std::printf("LIFE ticks=%d losses=%d errors=%d checked=%d\n",t+1,lost,errors,checked);
			}
			changed+=intervention;
		}
		for(int slot=0;slot<5;++slot)
			if(attempts[slot])std::printf("SLOT %s id=%d n=%d lost=%d\n",names[mode],slot,attempts[slot],losses[slot]);
		std::sort(time.begin(),time.end());
		double sum=0;for(auto u:time)sum+=u;
		std::printf("STRESS %s n=%d lost=%d changed=%d ticks=%zu active=%d errors=%d checked=%d mean=%.2f p95=%.2f p99=%.2f max=%.2f\n",names[mode],runs,lost,changed,time.size(),active,errors,checked,sum/time.size(),time[time.size()*95/100],time[time.size()*99/100],time.back());
	}
}
