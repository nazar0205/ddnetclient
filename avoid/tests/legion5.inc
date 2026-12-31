// Extra deterministic, non-advertised DDNet prediction worlds. The maps,
// withheld input queue and PRNG are private to the harness. Run unchanged
// against the control, including its lack of a balancing controller.
template<class Hold>
static void Legion5Lab(bool armed=false)
{
#include "defaults.h"
	const int seed=std::getenv("PASS")?std::atoi(std::getenv("PASS")):1;
	unsigned rng=0xfab1257u+7919u*seed;
	auto sample=[&](unsigned n){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return int(rng%n);};
	std::array<bool,MAX_CLIENTS> allies{};
	allies[0]=true;
	int balanced=0,active=0,casts=0,manual=0,falls=0;
	if(!armed)for(int trial=0;trial<32;++trial)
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
	if(!armed)std::printf("LAB5 balance n=32 steady=%d active=%d hookTicks=%d manual=%d unsafe=%d\n",balanced,active,casts,manual,falls);
	for(int variant=0;variant<4;++variant)
	{
		if(armed && variant!=1)continue;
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
			f.hammer=armed;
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
			if(std::getenv("LEGION_INCIDENTS") && (lost || (variant==1 && owner->m_FreezeTime) ||
				(variant==0 && gap>140.f) || (variant==3 && !contact)))
				std::printf("INCIDENT seed=%d variant=%d armed=%d trial=%d slot=%d lag=%d reason=%s gap=%.1f action=%s\n",
					seed,variant,armed,trial,id,lag,lost?"unsafe":variant==1?"rescue_timeout":variant==0?"follow_timeout":"no_contact",
					gap,ai.Status());
			drift+=int(gap);
			safe+=!lost;contacts+=contact;
			reached+=!lost && (variant==1?!owner->m_FreezeTime:gap<=140.f);
		}
		static const char *names[]={"follow","rescue","impulse","multi"};
		std::printf("LAB5 %s n=24 safe=%d reached=%d contact=%d meanGap=%d hookTicks=%d\n",
			armed?"rescueArmed":names[variant],safe,reached,contacts,drift/24,hooks);
	}
}

static void ReacquireLab()
{
#include "defaults.h"
	int lost=0,active=0,unsafe=0,reached=0,stuck=0;
	for(int n=0;n<16;n++){
		AvoidFixture f(16);
		f.hammer=true;
		const int id=n%4+1;
		auto *owner=f.w.GetCharacterById(0);
		auto *p=f.Spawn(id,800+n*2,561,0,0);p->m_IsLocal=true;
		f.w.m_LocalClientId=f.w.m_AvoidTargetId=id;
		CDummyAI ai;
		std::array<bool,MAX_CLIENTS> allies{};allies[0]=true;
		auto in=f.manual;
		int idle=0;
		for(int tick=0;tick<110;++tick){
			if(tick==5){delete owner;owner=nullptr;}
			if(tick==25){owner=f.Spawn(0,224,561,0,0);}
			in=ai.Step(f.w,id,0,dummy_ai::Guardian,allies,in,.016f,nullptr,true,700,true,100);
			if(!owner){lost++;active+=in.m_Direction<0;}
			p->OnDirectInput(&in);++f.w.m_GameTick;p->OnPredictedInput(&in);f.w.Tick();
			if(p->m_FreezeTime || p->Core()->HookedPlayer()>=0){++unsafe;break;}
			if(tick>25 && distance(owner->GetPos(),p->GetPos())>160 && !in.m_Direction && !in.m_Hook && !in.m_Jump)idle++;
		}
		reached+=owner && distance(owner->GetPos(),p->GetPos())<150;
		stuck+=idle>=25;
	}
	printf("REACQUIRE n=16 reached=%d idle=%d unsafe=%d lostTicks=%d towardLast=%d\n",reached,stuck,unsafe,lost,active);
}

// Same deterministic motions in both executables. Compare the full network
// representation AND the unrounded position and velocity bit for bit.
static void MotionParity()
{
#include "defaults.h"
	unsigned rng=12569781;
	auto draw=[&](unsigned n){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return int(rng%n);};
	for(int count:{1,4,16,64}){
		AvoidFixture f(16);
		for(int n=1;n<count;++n)f.Spawn(n,44+draw(925),55+draw(505),0,0);
		auto *actor=f.w.GetCharacterById(0);
		auto c=actor->GetCore();
		for(int t=0;t<50000;++t){
			c.m_Pos=vec2(48+draw(920),50+draw(510));c.m_Vel=vec2(draw(51)-25,draw(51)-25);
			if(t%3==1 && count>1)c.m_Pos=f.w.GetCharacterById(1)->GetPos()+vec2(draw(69)-34,draw(69)-34);
			if(t%13==2)c.m_Vel*=.0125f;
			c.m_Solo=t%14==1;c.m_Super=t%17==2;c.m_CollisionDisabled=t%11==0;
			c.Move();
			CNetObj_CharacterCore o{};c.Write(&o);
			fwrite(&o,sizeof o,1,stdout);fwrite(&c.m_Pos,sizeof(c.m_Pos),1,stdout);fwrite(&c.m_Vel,sizeof(c.m_Vel),1,stdout);
		}
	}
	// Compare actual index vectors, not just the final character core.
	AvoidFixture sweep(16);
	for(int i=0;i<int(sweep.W*sweep.H);++i)
	{
		if(i%3==0)sweep.tiles[i].m_Index=TILE_FREEZE;
		if(i%5==0)sweep.front[i].m_Index=TILE_DFREEZE;
	}
	for(int t=0;t<20000;++t)
	{
		const vec2 a=t%17==0?vec2(0,0):vec2(draw(1216)-96,draw(900)-96);
		const vec2 b=t%11==0?a:a+vec2(draw(601)-300,draw(277)-138)*(t%3?.07f:1.f);
		const auto cells=sweep.map.GetMapIndices(a,b,t%5);
		const unsigned size=cells.size();
		fwrite(&size,sizeof size,1,stdout);
		if(size)fwrite(cells.data(),sizeof(int),size,stdout);
	}

}
