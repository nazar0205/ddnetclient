// Compare the same unseen impulse streams against both binaries. Phase,
// interval and strength live only in this offline fixture.
static void PressureRecovery()
{
#include "defaults.h"
	g_Config.m_ClAvoid=g_Config.m_ClAvoidAntiPush=1;
	unsigned rng=0x5B1437u+7919u*(std::getenv("PASS")?std::atoi(std::getenv("PASS")):1);
	auto draw=[&](unsigned n){rng=rng*1664525u+1013904223u;return int((rng>>8)%n);};
	for(int mode=0;mode<4;++mode)
	{
		int lost=0,changed=0,unsafeAim=0,retreat=0,released=0,eligible=0;
		for(int j=0;j<48;++j)
		{
			AvoidFixture f(16);
			const int side=j%2?1:-1;
			const int gap=6+draw(24),period=4+draw(6),force=4+draw(9);
			auto *p=f.w.GetCharacterById(0);
			auto core=p->GetCore();
			core.m_Pos.x=336+side*(16-gap);
			p->SetCore(core);p->m_Pos=core.m_Pos;
			if(mode==0 || mode==2)f.Column(10+side,TILE_FREEZE);
			if(mode==1)f.Row(12+draw(4),TILE_FREEZE);
			if(mode==2)f.Column(10-side*2,TILE_FREEZE);
			CAvoid planner;
			bool moved=false,overrode=false;
			for(int t=0;t<42;++t)
			{
				if(t>=2 && t<24 && (t-2)%period==0)
					p->AddVelocity(vec2(side*force,mode==1?-force:0));
				auto in=f.manual;
				in.m_TargetX=side*169;in.m_TargetY=-79;
				if(mode==3)in.m_Fire=(t/6)&INPUT_STATE_MASK;
				const auto before=in;
				const bool applied=planner.Override(f.w,0,in,0,0.016f,in.m_Fire!=p->AvoidFire());
				overrode|=applied;
				moved|=in.m_Direction==-side;
				if(in.m_Fire!=before.m_Fire || (planner.SteeringOnly() &&
					(in.m_Jump!=before.m_Jump || in.m_Hook!=before.m_Hook ||
						in.m_TargetX!=before.m_TargetX || in.m_TargetY!=before.m_TargetY)))++unsafeAim;
				if(t==41){++eligible;released+=!applied;}
				p->OnDirectInput(&in);++f.w.m_GameTick;p->OnPredictedInput(&in);f.w.Tick();
				if(f.Lost()){++lost;break;}
			}
			changed+=overrode;retreat+=moved;
		}
		std::printf("EDGE-RECOVERY mode=%d n=48 lost=%d retreat=%d changed=%d released=%d eligible=%d inputErrors=%d\n",
			mode,lost,retreat,changed,released,eligible,unsafeAim);
		Require(!unsafeAim,"pressure steering changed a protected field");
	}
}
static void EdgeCeiling()
{
#include "defaults.h"
	g_Config.m_ClAvoid=1;
	g_Config.m_ClAvoidAntiPush=1;
	int lost=0;
	for(int dir : {-1,1})
	for(int gap : {1,3,5})
	for(int held : {0,1})
	{
		AvoidFixture f(16);
		f.Column(10+dir,TILE_FREEZE);
		f.Row(16,TILE_FREEZE);
		auto *p=f.w.GetCharacterById(0);
		auto core=p->GetCore();
		core.m_Pos.x=336+dir*(16-gap);
		p->SetCore(core);
		CAvoid planner;
		for(int t=0;t<16;++t)
		{
			auto in=f.manual;
			in.m_Direction=dir;
			in.m_Jump=t==held;
			planner.Override(f.w,0,in,0,0.016f,false);
			p->OnDirectInput(&in);
			++f.w.m_GameTick;
			p->OnPredictedInput(&in);
			f.w.Tick();
			if(f.Lost()){++lost;break;}
		}
	}
	std::printf("EDGE-CEILING n=12 lost=%d\n",lost);
	Require(!lost,"steering must not block ceiling avoidance");
}

// Extra deterministic layouts for the headless DDNet client. No synthetic
// outcome flags: count actual collision, hammer contact and sustained freeze.
static void LegionLab()
{
	EdgeCeiling();
	PressureRecovery();
#include "defaults.h"
	g_Config.m_ClAvoid=1;
	g_Config.m_ClAvoidAntiPush=1;
	int checked=0;
	for(int x:{230,278,300,378,412,470})
	{
		AvoidFixture f(16);
		f.hammer=true;
		f.Row(15,TILE_FREEZE);
		f.Spawn(1,x,561,x<336?3:-3,0);
		checked+=f.VerifyEquivalentHits();
	}
	Require(checked>0,"equivalent replay coverage");
	std::printf("PASS duplicate hammer replay parity n=%d\n",checked);
	for(int mode=0;mode<6;++mode)
	{
		int lost=0,reverse=0,oscillation=0,changed=0,restored=0;
		float retreat=0.f;
		for(int j=0;j<16;++j)
		{
			AvoidFixture f(16);
			const int side=j%2?1:-1;
			const float edge=side>0?352.f:320.f;
			f.Column(side>0?11:9,TILE_FREEZE);
			auto *p=f.w.GetCharacterById(0);
			auto core=p->GetCore();
			core.m_Pos.x=edge-side*(mode>=4?1:3+j/2);
			p->SetCore(core);
			const float start=core.m_Pos.x;
			CAvoid planner;
			int prior=0;
			bool counter=false;
			for(int t=0;t<42;++t)
			{
				auto in=f.manual;
				in.m_Direction=mode==1 || mode>=4?side:0;
				if(mode==4)
				{
					in.m_TargetX=-side*127;in.m_TargetY=-377;
					in.m_Hook=t%15<5;in.m_Jump=t==0 || t==9;in.m_Fire=(t/6*2)&INPUT_STATE_MASK;
				}
				if(mode==5 && t==10)
				{
					auto corrected=p->GetCore();corrected.m_Pos.x-=side*64.f;
					p->SetCore(corrected);
				}
				if(mode<4 && (t==2 || (mode==2 && t%5==2) || (mode==3 && t>=2 && t<30)))
					p->AddVelocity(vec2(side*(mode==0?4.f:mode==1?7.f:mode==2?3.f:1.f),0));
				auto before=in;
				planner.Override(f.w,0,in,0,0.016f,in.m_Fire!=p->AvoidFire());
				if(mode==5 && t==10)restored+=in.m_Direction==side;
				before.m_Direction=in.m_Direction;
				if(planner.SteeringOnly())
					Require(!std::memcmp(&before,&in,sizeof(in)),"Anti-Push changed non-direction input");
				if(std::memcmp(&before,&in,sizeof(in)))++changed;
				if(in.m_Direction==-side)counter=true;
				if(prior*in.m_Direction<0)++oscillation;
				prior=in.m_Direction;
				p->OnDirectInput(&in);++f.w.m_GameTick;p->OnPredictedInput(&in);f.w.Tick();
				if(f.Lost()){++lost;break;}
			}
			reverse+=counter;
			if(mode!=5)retreat+=std::max(0.f,(start-p->GetPos().x)*side);
		}
		std::printf("EDGE-LAB mode=%d n=16 lost=%d counter=%d switched=%d otherFields=%d meanBack=%.2f restored=%d\n",
			mode,lost,reverse,oscillation,changed,retreat/16.f,restored);
		Require(!lost,"Anti-Push edge safety");
		if(mode==4) Require(!changed,"manual jump, hook, fire and aim");
		if(mode==5) Require(restored==16,"edge release on correction");
	}
	// Layouts 7 and 8 use a moving whitelisted blocker in open and low
	// passages. "back" counts hits with no first-tick advance toward the
	// right-hand strip, not a judgment about a later defensive benefit.
	for(int layout=0;layout<9;++layout)
	{
		int shots=0,misses=0,fruitless=0;
		int saves=0,delay=0,lost=0,collateral=0,idle=0,hits=0,grabs=0;
		const bool rescue=layout<4 || layout>=7;
		for(int j=0;j<16;++j)
		{
			AvoidFixture f(16);
			f.hammer=true;
			auto *self=f.Spawn(1,rescue?441+j*6:layout==4?544+j*2:480,561,0,0);
			f.w.m_LocalClientId=1;
			self->m_IsLocal=true;
			auto *target=rescue?f.w.GetCharacterById(0):f.Spawn(2,layout==4?500:538+j*5,561,0,0);
			CCharacter *block=nullptr;
			std::array<bool,MAX_CLIENTS> allies{};
			allies[0]=true;
			if(rescue)
			{
				target->m_FreezeTime=145;
				block=f.Spawn(2,layout==1?398:368+j%4,561,0,0);
				block->m_FreezeTime=145;
				if(layout>=7)
				{
					block->m_FreezeTime=0;
					allies[2]=true;
					if(layout==8)f.Row(15,TILE_SOLID);
				}
				if(layout==2){f.Spawn(3,404+j%4,561,0,0)->m_FreezeTime=145;allies[2]=allies[3]=true;}
				if(layout==3)f.Row(15,TILE_SOLID);
			}
			else f.Column(layout==4?20:22,TILE_FREEZE);
			f.w.m_AvoidTargetId=1;f.w.m_AvoidStrikeTarget=target->GetCid();
			CDummyAI ai;
			CNetObj_PlayerInput input{};
			int quiet=0;
			bool jam=false,bad=false,hook=false;
			vec2 pos=self->GetPos();
			for(int t=1;t<=120;++t)
			{
				const int oldFire=input.m_Fire;
				const float oldX=target->GetPos().x;
				input=ai.Step(f.w,1,0,rescue?dummy_ai::Guardian:dummy_ai::Aggressive,allies,input,0.016f,nullptr,false,1200);
				auto peer=f.manual;
				if(layout==6){peer.m_Direction=-1;peer.m_Jump=t%18==4;peer.m_Hook=t%21<12;peer.m_TargetX=-200;peer.m_TargetY=-330;}
				f.w.m_AvoidStrikeConnected=false;
				self->OnDirectInput(&input);
				if(!rescue)target->OnDirectInput(&peer);
				if(layout>=7)
				{
					peer.m_Direction=(t/12)%2?-1:1;
					peer.m_Jump=t%30==5;
					block->OnDirectInput(&peer);
				}
				++f.w.m_GameTick;self->OnPredictedInput(&input);
				if(!rescue)target->OnPredictedInput(&peer);
				if(layout>=7)block->OnPredictedInput(&peer);
				f.w.Tick();
				hits+=f.w.m_AvoidStrikeConnected;
				if(input.m_Fire!=oldFire)
				{
					++shots;
					misses+=!f.w.m_AvoidStrikeConnected;
					fruitless+=!rescue && f.w.m_AvoidStrikeConnected && target->GetPos().x<=oldX;
				}
				hook|=self->Core()->HookedPlayer()==target->GetCid();
				bad|=block && ((layout<7 && !block->m_FreezeTime) || self->Core()->HookedPlayer()==2 ||
					(layout==2 && (!f.w.GetCharacterById(3)->m_FreezeTime || self->Core()->HookedPlayer()==3)));
				if(self->m_FreezeTime){++lost;break;}
				if(rescue && !target->m_FreezeTime){++saves;delay+=t;break;}
				if(distance(pos,self->GetPos())>10.f || f.w.m_AvoidStrikeConnected || (target->m_FreezeTime && !rescue))
				{quiet=0;pos=self->GetPos();}
				else if(++quiet==20)jam=true;
			}
			if(!rescue && RemainsFrozen(f,*self,*target,input))++saves;
			idle+=jam;collateral+=bad;grabs+=hook;
		}
		std::printf("TEAM-LAB layout=%d n=16 success=%d ticks=%d unsafe=%d collateral=%d stuck=%d hits=%d grabbed=%d shots=%d misses=%d back=%d\n",
			layout,saves,delay,lost,collateral,idle,hits,grabs,shots,misses,fruitless);
	}
}
