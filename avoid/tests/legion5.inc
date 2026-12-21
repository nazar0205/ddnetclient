// Extra deterministic, non-advertised DDNet prediction worlds. The maps,
// withheld input queue and PRNG are private to the harness. Run unchanged
// against the control, including its lack of a balancing controller.
template<class Hold>
static void Legion5Lab()
{
#include "defaults.h"
	const int seed=std::getenv("PASS")?std::atoi(std::getenv("PASS")):1;
	unsigned rng=0xfab1257u+7919u*seed;
	auto sample=[&](unsigned n){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return int(rng%n);};
	std::array<bool,MAX_CLIENTS> allies{};
	allies[0]=true;
	int balanced=0,active=0,casts=0,manual=0,falls=0;
	for(int trial=0;trial<32;++trial)
	{
		AvoidFixture f(16);
		f.Row(8+sample(4),TILE_SOLID);
		const int id=1+trial%4;
		auto *base=f.w.GetCharacterById(0);
		base->m_FreezeTime=180;
		const int side=trial%2?1:-1;
		auto *p=f.Spawn(id,336+side*sample(9),532,0,0);
		f.w.m_AvoidTargetId=f.w.m_LocalClientId=id;p->m_IsLocal=true;
		Hold hold;
		bool steady=true,used=false;
		for(int tick=0;tick<100;++tick)
		{
			if(tick%30==15)p->AddVelocity(vec2(side*(1+trial%3),0));
			auto in=f.manual;
			if constexpr(requires { hold.Balance(f.w,id,in,true); })
			{
				auto cmd=in;
				cmd.m_Hook=1;
				Require(!hold.Balance(f.w,id,cmd,true) && cmd.m_Hook && cmd.m_TargetX==in.m_TargetX,"protect manual hook");
				Require(!hold.Balance(f.w,id,in,false) && !in.m_Hook && !in.m_Direction,"disabled balance");
				++manual;
				used|=hold.Balance(f.w,id,in,true);
			}
			casts+=in.m_Hook;
			p->OnDirectInput(&in);++f.w.m_GameTick;
			p->OnPredictedInput(&in);f.w.Tick();
			const auto d=base->GetPos()-p->GetPos();
			steady&=std::abs(d.x)<22 && d.y>16 && d.y<65 && !p->m_FreezeTime;
			if(p->Core()->HookedPlayer()>=0 || p->m_FreezeTime){++falls;break;}
		}
		balanced+=steady;active+=used;
	}
	std::printf("LAB5 balance n=32 steady=%d active=%d hookTicks=%d manual=%d unsafe=%d\n",balanced,active,casts,manual,falls);
	for(int variant=0;variant<4;++variant)
	{
		int reached=0,safe=0,hooks=0,drift=0,contacts=0;
		for(int trial=0;trial<24;++trial)
		{
			AvoidFixture f(16);
			const int side=trial%2?1:-1,id=trial%4+1;
			const int x=496-210*side;
			auto *owner=f.w.GetCharacterById(0);
			auto core=owner->GetCore();
			core.m_Pos=vec2(496+side*210,561);
			owner->SetCore(core);owner->m_Pos=core.m_Pos;
			++f.w.m_GameTick;f.w.Tick();
			const int top=13+sample(4),col=14+sample(3);
			if(variant<=1)
			{
				for(int y=top;y<18;++y)f.tiles[y*f.W+col].m_Index=TILE_SOLID;
				f.Row(5+sample(4),TILE_SOLID);
				if(variant)owner->m_FreezeTime=150;
			}
			else
			{
				f.Column((x/32)-side*(3+sample(3)),TILE_FREEZE);
				f.Row(8,TILE_SOLID);
			}
			auto *p=f.Spawn(id,x,561,0,0);
			f.w.m_AvoidTargetId=f.w.m_LocalClientId=id;p->m_IsLocal=true;
			auto *left=variant==3?f.Spawn(8,x-side*100,561,0,0):nullptr;
			auto *right=variant==3?f.Spawn(9,x+side*110,561,0,0):nullptr;
			g_Config.m_ClAvoidMultiThreat=variant==3;
			CDummyAI ai;
			CAiBudget shared;
			std::array<CNetObj_PlayerInput,6> queue{};
			auto previous=f.manual;
			const int lag=trial%3*2;
			bool lost=false,contact=false;
			for(int t=0;t<120;++t)
			{
				if(variant==2 && t%15==4)p->AddVelocity(vec2(-side*(8+sample(7)),-sample(6)));
				const auto start=p->GetPos();
				previous=ai.Step(f.w,id,0,variant==3?dummy_ai::Aggressive:dummy_ai::Guardian,
					allies,previous,.025f,&shared,true,trial%2?350:750,true,100);
				Require(start==p->GetPos(),"planner mutated source");
				queue[t%6]=previous;
				auto in=t<lag?f.manual:queue[(t-lag)%6];
				for(auto *opponent:{left,right})if(opponent)
				{
					auto action=f.manual;
					const auto d=p->GetPos()-opponent->GetPos();
					action.m_TargetX=int(10*d.x);action.m_TargetY=int(10*d.y);
					action.m_Hook=(t+opponent->GetCid()*7)%25<18;
					opponent->OnDirectInput(&action);opponent->OnPredictedInput(&action);
				}
				hooks+=in.m_Hook;
				p->OnDirectInput(&in);++f.w.m_GameTick;
				p->OnPredictedInput(&in);f.w.Tick();
				contact|=p->Core()->HookedPlayer()>=8;
				lost=p->m_FreezeTime || p->GameLayerClipped(p->GetPos());
				if(lost)break;
				if(variant==1 && !owner->m_FreezeTime)break;
			}
			const float gap=distance(p->GetPos(),owner->GetPos());
			drift+=int(gap);
			safe+=!lost;contacts+=contact;
			reached+=!lost && (variant==1?!owner->m_FreezeTime:gap<=140.f);
		}
		static const char *names[]={"follow","rescue","impulse","multi"};
		std::printf("LAB5 %s n=24 safe=%d reached=%d contact=%d meanGap=%d hookTicks=%d\n",
			names[variant],safe,reached,contacts,drift/24,hooks);
	}
}
