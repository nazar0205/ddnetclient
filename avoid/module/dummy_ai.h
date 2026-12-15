#pragma once
#include "dummy_logic.h"
#include "ai_budget.h"
#include <cstring>
#include "hammer_logic.h"
#include <array>
#include <chrono>
#include <engine/shared/config.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>
#include <game/mapitems.h>

namespace dummy_ai
{
inline FreezeSample SampleFreeze(CCollision &map,const CCharacter &p)
{
	const auto *k=p.Core();
	const int state=(p.m_FreezeTime>0?Normal:0)|(k->m_DeepFrozen?Deep:0)|(k->m_LiveFrozen?Live:0);
	const int i=map.GetPureMapIndex(p.GetPos());
	auto mask=[](int t){return t==TILE_FREEZE?Normal:t==TILE_DFREEZE?Deep:t==TILE_LFREEZE?Live:0;};
	return {state,i<0?0:mask(map.GetTileIndex(i))|mask(map.GetFrontTileIndex(i))};
}
}

class CDummyAI
{
	using Clock=std::chrono::steady_clock;
	struct Action { int dir=0,jump=0,hook=0; bool swing=false; vec2 aim=vec2(0,-1); };
	struct Evaluation { float score=-1e30f; bool complete=false; };
	struct CombatPlan
	{
		Action first{},second{};
		int split=101,kind=0;
		std::array<Action,4> extra{};
		std::array<int,4> starts{101,101,101,101};

		bool Append(int tick,Action move)
		{
			if(tick<=0 || tick>=101)return false;
			if(split==101){split=tick;second=move;return true;}
			if(tick<=split)return false;
			for(size_t i=0;i<starts.size();++i)
			{
				if(starts[i]==101){starts[i]=tick;extra[i]=move;return true;}
				if(tick<=starts[i])return false;
			}
			return false;
		}
	};
	CombatPlan m_Combat{};
	std::array<std::array<float,5>,MAX_CLIENTS> m_Learned{};
	int m_ProgressTick=-1,m_ProgressTarget=-1;
	float m_BestGap=0.f,m_BestHazard=0.f,m_LastHazard=0.f;
	bool m_WasInside=false;
	int m_VerifiedBranches=0;
	int m_CombatTick=-1,m_ObserveTick=-1,m_LastFireTick=-1,m_ObserveId=-1;
	int m_ObservedKind=0,m_CombatPower=-1;
	float m_ObserveDistance=0.f;
	bool m_ObserveFrozen=false;
	enum Reaction { Observed, Evade, Counter, RunLeft, RunRight, DoubleJump, Anchor, Resist };
	struct Scenario { Reaction reaction=Observed; float probability=0.f; };
	struct Forecast
	{
		std::array<Scenario,4> paths{};
		int count=0;
		void Add(Reaction r,float weight){paths[count++]={r,weight};}
		void Normalize()
		{
			float total=0.f;
			for(int i=0;i<count;++i)total+=paths[i].probability;
			for(int i=0;i<count;++i)paths[i].probability/=total;
		}
		float Robust(const std::array<float,4> &scores)const
		{
			float expected=0.f,worst=scores[0];
			for(int i=0;i<count;++i)
			{
				expected+=paths[i].probability*scores[i];
				worst=std::min(worst,scores[i]);
			}
			const float downside=std::clamp(0.65f*(1.f-paths[0].probability),0.12f,0.42f);
			return expected*(1.f-downside)+worst*downside;
		}
	};
	struct Profile
	{
		float direction=0.f,jump=0.f,hook=0.f;
		int tick=-1,lastJump=-1,jumpCount=0,previousMask=0;
		float quiet=0.f,lastVy=0.f,turns=0.f,acceleration=0.f,lastVx=0.f;
		int lastDir=0;
		void Update(CCharacter &p,int now)
		{
			if(tick==now)return;
			if(now<tick || now-tick>150)*this={};
			const auto input=p.AvoidInput();
			if(tick>=0 && now-tick<=3)
			{
				turns=turns*0.87f+(lastDir*input.m_Direction<0?0.13f:0.f);
				const float change=(p.Core()->m_Vel.x-lastVx)/(now-tick);
				acceleration=0.75f*acceleration+0.25f*std::clamp(change,-8.f,8.f);
			}
			const bool idle=!input.m_Direction && !input.m_Hook && length(p.Core()->m_Vel)<1.f;
			quiet=idle?std::min(1.f,quiet+0.18f):quiet*0.55f;
			lastVx=p.Core()->m_Vel.x;
			lastDir=input.m_Direction;
			direction=direction*0.9f+lastDir*0.1f;
			const auto *core=p.Core();
			const bool event=(core->m_TriggeredEvents & (COREEVENT_GROUND_JUMP|COREEVENT_AIR_JUMP))!=0;
			const bool edge=tick>=0 && now-tick<=3 && ((core->m_Jumped & ~previousMask & 3) ||
				core->m_JumpedTotal>jumpCount) && core->m_Vel.y<0.f && core->m_Vel.y<lastVy-1.f;
			if(event || edge)lastJump=now;
			previousMask=core->m_Jumped;
			jumpCount=core->m_JumpedTotal;
			lastVy=core->m_Vel.y;
			jump=jump*0.92f+((event || edge)?0.25f:0.f);
			hook=hook*0.9f+(input.m_Hook?0.1f:0.f);
			tick=now;
		}
		Forecast Predict(int now,bool predict,bool counter,bool extra)const
		{
			// Relative likelihoods over the selected hypotheses, with a floor for unseen actions.
			Forecast result;
			result.Add(Observed,1.f+std::abs(direction)+quiet*2.f);
			if(predict)
			{
				const float bias=std::clamp(direction+0.12f*acceleration,-1.f,1.f);
				const float recent=lastJump>=0 && now-lastJump<8?0.55f:0.f;
				std::array<Scenario,6> choices{{
					{RunLeft,0.12f+std::max(0.f,-bias)},
					{RunRight,0.12f+std::max(0.f,bias)},
					{DoubleJump,0.23f+jump*2.f+recent},
					{Anchor,0.18f+hook*1.6f},
					{Resist,0.16f+turns*3.f},
					{Evade,0.32f+turns}}};
				// Continuing in the same direction is already in Observed.
				for(auto &c:choices)
					if((lastDir<0 && c.reaction==RunLeft) || (lastDir>0 && c.reaction==RunRight))
						c.probability=0.f;
				for(int j=0;j<(extra?2:1);++j)
				{
					auto best=std::max_element(choices.begin(),choices.end(),[](const Scenario &a,const Scenario &b){
						return a.probability<b.probability;
					});
					result.Add(best->reaction,best->probability);
					best->probability=0.f;
				}
			}
			if(counter)result.Add(Counter,0.24f+hook*0.4f);
			result.Normalize();
			return result;
		}
	};
	std::array<Profile,MAX_CLIENTS> m_Profiles{};
	std::array<std::array<char,MAX_NAME_LENGTH>,MAX_CLIENTS> m_Names{};
	Clock::time_point m_End=Clock::time_point::max();
	int m_RouteTick=-1,m_RouteTarget=-1;
	vec2 m_RouteStart{},m_RouteGoal{},m_RoutePoint{};
	std::array<vec2,64> m_Trail{};
	int m_TrailHead=0,m_TrailSize=0,m_TrailTick=-1,m_Owner=-1;
	CGameWorld m_Sim;
	int m_LastTick=-1,m_LastTarget=-1,m_LastMode=0;
	Action m_Action{};
	const char *m_Status="Off";
	bool m_Owned=false,m_LastRescue=false;
	std::array<bool,MAX_CLIENTS> m_Allies{};
	int m_Follow=300;
	int m_LastThreat=-1,m_RescueId=-1,m_SafeSince=-1;
	bool m_LastDanger=false;
	bool Allied(int id)const{return id>=0 && id<MAX_CLIENTS && m_Allies[id];}
	static bool RiskSoon(CGameWorld &world,CCharacter &p,int ticks)
	{
		auto pos=p.GetPos(),vel=p.Core()->m_Vel;
		const float gravity=world.GetTuning(p.GetOverriddenTuneZone())->m_Gravity;
		for(int i=0;i<ticks;++i)
		{
			vel.y+=gravity;
			if(length(vel)>80.f)vel=normalize(vel)*80.f;
			world.Collision()->MoveBox(&pos,&vel,CCharacterCore::PhysicalSizeVec2(),vec2(0,0));
			if(TileRisk(*world.Collision(),pos))return true;
		}
		return false;
	}
	int Threat(CGameWorld &world,CCharacter &self)const
	{
		int best=-1;float rank=1e30f;
		for(int i=0;i<MAX_CLIENTS;++i)
		{
			auto *p=world.GetCharacterById(i);
			if(!p || p==&self || Allied(i) || Frozen(*p) || !self.CanCollide(i))continue;
			const float d=distance(p->GetPos(),self.GetPos());
			const bool pulling=p->Core()->HookedPlayer()==self.GetCid();
			if(!pulling && (d>360.f || world.Collision()->IntersectLine(self.GetPos(),p->GetPos(),nullptr,nullptr)))continue;
			const float r=d-(pulling?500.f:0.f)-(p->GetActiveWeapon()==WEAPON_HAMMER?40.f:0.f);
			if(r<rank){rank=r;best=i;}
		}
		return best;
	}
	static bool Frozen(const CCharacter &p)
	{
		const auto *k=p.Core();
		return p.m_FreezeTime!=0 || k->m_DeepFrozen || k->m_LiveFrozen || k->m_IsInFreeze;
	}
	static bool FreezeTile(int t){return t==TILE_FREEZE || t==TILE_DFREEZE || t==TILE_LFREEZE;}
	static bool OnFreeze(CCollision &map,vec2 pos)
	{
		const int i=map.GetPureMapIndex(pos);
		return FreezeTile(map.GetTileIndex(i)) || FreezeTile(map.GetFrontTileIndex(i));
	}
	static bool NeedsReturn(CCollision &map,const CCharacter &p)
	{
		const auto *k=p.Core();
		const auto sample=dummy_ai::SampleFreeze(map,p);
		if(!sample.state)return false;
		if(!sample.Inside())return true;
		auto pos=p.GetPos();
		// Watch a sliding target until it comes to rest inside the strip.
		auto vel=k->m_Vel;
		for(int i=0;i<3;++i)
		{
			vel.y+=k->m_Tuning.m_Gravity;
			map.MoveBox(&pos,&vel,CCharacterCore::PhysicalSizeVec2(),vec2(0,0));
			if(!OnFreeze(map,pos))return true;
		}
		return false;
	}
	static bool HazardTile(int t){return FreezeTile(t) || t==TILE_DEATH;}
	static bool TileRisk(CCollision &map,vec2 p)
	{
		for(float x:{-9.f,9.f})for(float y:{-9.f,9.f})
		{
			const int idx=map.GetPureMapIndex(p+vec2(x,y));
			if(HazardTile(map.GetTileIndex(idx)) || HazardTile(map.GetFrontTileIndex(idx)))return true;
		}
		return false;
	}
	// Map tiles are immutable for the duration of a single planner call.
	// Cache tile centers only. Compute the exact distance for each simulated position.
	struct Neighborhood
	{
		int x=0,y=0,count=-1;
		std::array<vec2,121> centers;
	};
	std::array<Neighborhood,32> m_Nearby{};
	static float DistanceToFreeze(CCollision &map,vec2 p,vec2 *nearest,Neighborhood &area)
	{
		const int cx=(int)(p.x/32),cy=(int)(p.y/32);
		if(area.count<0 || area.x!=cx || area.y!=cy)
		{
			area.x=cx;
			area.y=cy;
			area.count=0;
			const int w=map.GetWidth(),h=map.GetHeight();
			for(int y=std::max(0,cy-5);y<=std::min(h-1,cy+5);++y)
			for(int x=std::max(0,cx-5);x<=std::min(w-1,cx+5);++x)
			{
				const int idx=y*w+x;
				if(FreezeTile(map.GetTileIndex(idx)) || FreezeTile(map.GetFrontTileIndex(idx)))
					area.centers[area.count++]=map.GetPos(idx);
			}
		}
		float best=192.f*192.f;
		for(int i=0;i<area.count;++i)
		{
			const vec2 d=area.centers[i]-p;
			const float squared=dot(d,d);
			if(squared<best)
			{
				best=squared;
				if(nearest)*nearest=area.centers[i];
			}
		}
		return std::sqrt(best);
	}
	float FreezeDistance(CCollision &map,vec2 p,vec2 *nearest=nullptr)
	{
		const unsigned key=unsigned(int(p.x/32))+11u*unsigned(int(p.y/32));
		return DistanceToFreeze(map,p,nearest,m_Nearby[key%m_Nearby.size()]);
	}
	static vec2 Navigation(CCollision &map,vec2 start,vec2 goal)
	{
		constexpr int N=21,C=N/2;
		const int sx=(int)(start.x/32),sy=(int)(start.y/32);
		std::array<bool,N*N> freeCells{};
		for(int y=0;y<N;++y)for(int x=0;x<N;++x)
		{
			const int mx=sx+x-C,my=sy+y-C;
			if(mx<0||my<0||mx>=map.GetWidth()||my>=map.GetHeight())continue;
			const vec2 at(mx*32.f+16.f,my*32.f+16.f);
			freeCells[y*N+x]=!map.TestBox(at,CCharacterCore::PhysicalSizeVec2())&&!TileRisk(map,at);
		}
		const int gx=std::clamp((int)(goal.x/32)-sx+C,-N,2*N);
		const int gy=std::clamp((int)(goal.y/32)-sy+C,-N,2*N);
		const int cell=dummy_ai::Waypoint<N>(freeCells,C*N+C,gx,gy);
		if(cell==C*N+C)return start;
		return vec2((sx+cell%N-C)*32.f+16.f,(sy+cell/N-C)*32.f+16.f);
	}
	static Action At(const CombatPlan &plan,int tick)
	{
		Action a=tick>=plan.split?plan.second:plan.first;
		int phase=tick>=plan.split?tick-plan.split:tick;
		for(size_t i=0;i<plan.starts.size() && tick>=plan.starts[i];++i)
		{
			a=plan.extra[i];
			phase=tick-plan.starts[i];
		}
		if(phase>1)a.jump=0;
		return a;
	}
	static void React(CCharacter &target,CCharacter &self,Reaction reaction,int tick)
	{
		if(reaction==Observed || Frozen(target))return;
		auto in=target.AvoidInput();
		in.m_PlayerFlags=PLAYERFLAG_PLAYING;
		const auto delta=self.GetPos()-target.GetPos();
		const int toward=delta.x>=0?1:-1;
		in.m_Direction=reaction==Counter?toward:-toward;
		// Keep lateral motion independent of jumps and terrain hooks.
		if(reaction==DoubleJump || reaction==Anchor)
			in.m_Direction=target.AvoidInput().m_Direction;
		if(reaction==RunLeft)in.m_Direction=-1;
		if(reaction==RunRight)in.m_Direction=1;
		if(reaction==Resist)in.m_Direction=target.Core()->m_Vel.x>0?-1:1;
		in.m_Jump=(reaction==DoubleJump && (tick==1 || tick==6)) ||
			((reaction==Evade || reaction==Counter) && tick==0);
		in.m_Hook=reaction==Counter && length(delta)<380.f;
		if(reaction==Anchor)
		{
			in.m_Hook=1;
			const auto *core=target.Core();
			if(core->m_HookState==HOOK_IDLE)
			{
				in.m_TargetX=-toward*120;
				in.m_TargetY=-400;
			}
		}
		if(reaction==Counter)
		{
			const auto aim=avoid_hammer::Toward(delta.x,delta.y);
			in.m_TargetX=aim.x;in.m_TargetY=aim.y;
			const bool strike=target.AvoidHammerReady() && length(delta)<63.f;
			in.m_Fire=dummy_ai::Fire(target.AvoidFire(),strike,INPUT_STATE_MASK);
			target.OnDirectInput(&in);
		}
		target.OnPredictedInput(&in);
	}
	bool CanSwing(CGameWorld &world,CCharacter &self,CCharacter &target,vec2 aim,bool guardian,int ownerId)
	{
		if(!self.AvoidHammerReady() || self.HammerHitDisabled())return false;
		const auto origin=self.GetPos();
		const auto offset=target.GetPos()-origin;
		const auto radius=self.GetProximityRadius();
		const auto wire=avoid_hammer::Toward(aim.x,aim.y);
		if(!avoid_hammer::Hits(wire,offset.x,offset.y,radius,target.GetProximityRadius()))return false;
		// Guardian never deliberately swings through another collidable tee.
		for(int i=0;i<MAX_CLIENTS;++i)
		{
			auto *p=world.GetCharacterById(i);
			if(!p || p==&self || p==&target || !self.CanCollide(i) || (!guardian && i!=ownerId && !Allied(i)))continue;
			const auto d=p->GetPos()-origin;
			if(avoid_hammer::Hits(wire,d.x,d.y,radius,p->GetProximityRadius()))return false;
		}
		return true;
	}
	bool SafeHook(CGameWorld &world,CCharacter &self,CCharacter *target,const Action &a,bool guardian,bool rescue)const
	{
		if(!a.hook)return true;
		const auto *k=self.Core();
		const int held=k->HookedPlayer(),targetId=target?target->GetCid():-1;
		auto forbidden=[&](int i){return (guardian && (!rescue || i!=targetId)) ||
			dummy_ai::ProtectedHook(i,targetId,rescue,Allied(i));};
		if(held>=0)return !forbidden(held);
		if(k->m_HookState!=HOOK_IDLE)return true;
		const auto origin=self.GetPos();
		const float reach=std::clamp((float)world.GetTuning(self.GetOverriddenTuneZone())->m_HookLength,0.f,1600.f);
		const auto wire=avoid_hammer::Toward(a.aim.x,a.aim.y);
		const auto dir=normalize(vec2(wire.x,wire.y));
		vec2 end=origin+dir*reach;
		world.Collision()->IntersectLineTeleHook(origin,end,&end,nullptr);
		const float limit=distance(origin,end);
		for(int i=0;i<MAX_CLIENTS;++i)
		{
			auto *p=world.GetCharacterById(i);
			if(!p || p==&self || !self.CanCollide(i) || !forbidden(i))continue;
			const auto d=p->GetPos()-origin;
			const float along=dot(d,dir);
			if(along>=0.f && along<=limit+32.f && length(d-dir*along)<36.f)return false;
		}
		return true;
	}
	CNetObj_PlayerInput Input(CGameWorld &world,CCharacter &self,CCharacter *target,
		Action a,int fire,bool guardian,int ownerId,bool rescue=false)
	{
		if(!target){a.swing=false;a.hook=0;}
		if(target && !guardian && a.hook && g_Config.m_ClAvoidDummyFreezeIntel &&
			dot(target->Core()->m_Vel,target->GetPos()-self.GetPos())>0.f &&
			FreezeDistance(*world.Collision(),target->GetPos()+target->Core()->m_Vel*2.f)+3.f<FreezeDistance(*world.Collision(),target->GetPos()))
			a.hook=0;
		if(!SafeHook(world,self,target,a,guardian,rescue))a.hook=0;
		if(guardian && !rescue)a.swing=false;
		if(target && a.swing && !a.hook)a.aim=target->GetPos()-self.GetPos();
		CNetObj_PlayerInput in{};
		in.m_PlayerFlags=PLAYERFLAG_PLAYING;
		in.m_Direction=a.dir;in.m_Jump=a.jump;in.m_Hook=a.hook;
		in.m_WantedWeapon=WEAPON_HAMMER+1;
		const auto aim=avoid_hammer::Toward(a.aim.x,a.aim.y);
		in.m_TargetX=aim.x;in.m_TargetY=aim.y;
		const bool swing=a.swing && target && !Frozen(self) &&
			(guardian?(rescue && Frozen(*target)):((!Frozen(*target) || NeedsReturn(*world.Collision(),*target)) && !Allied(target->GetCid()))) && CanSwing(world,self,*target,a.aim,guardian,ownerId);
		in.m_Fire=world.GameTick()==m_LastFireTick?fire:dummy_ai::Fire(fire,swing,INPUT_STATE_MASK);
		return in;
	}
	Evaluation Trial(CGameWorld &source,int selfId,int targetId,int ownerId,int mode,bool rescue,
		const Action &action,int horizon,float follow,int fire,Clock::time_point deadline,
		const CombatPlan *plan=nullptr,Reaction reaction=Observed,vec2 waypoint=vec2(0,0),bool navigation=false,int threatId=-1,
		vec2 *intercept=nullptr)
	{
		if(Clock::now()>=deadline)return {};
		m_Sim.CopyWorldAvoid(&source);
		m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=selfId;
		auto &cfg=m_Sim.m_WorldConfig;
		cfg.m_PredictEvents=false;
		cfg.m_PredictTiles=cfg.m_PredictDDRace=cfg.m_PredictWeapons=true;
		cfg.m_PredictFreeze=1;
		auto *self=m_Sim.GetCharacterById(selfId);
		auto *target=m_Sim.GetCharacterById(targetId);
		if(!self)return {};
		const bool guardian=mode==dummy_ai::Guardian;
		const vec2 start=self->GetPos();
		const bool combat=plan && !guardian;
		const bool freezeIntel=combat && g_Config.m_ClAvoidDummyFreezeIntel;
		const float aggression=combat?g_Config.m_ClAvoidDummyAggression*0.01f:1.f;
		const float initialHazard=freezeIntel&&target?FreezeDistance(*m_Sim.Collision(),target->GetPos()):0.f;
		const bool initialFrozen=target&&Frozen(*target);
		float reward=0.f,safetyCost=0.f;
		float closestHazard=initialHazard;
		int safeRescueTicks=0,insideTicks=0;
		bool hooked=false;
		float pushProgress=0.f;
		for(int tick=0;tick<horizon;++tick)
		{
			if(Clock::now()>=deadline)return {};
			Action a=plan?At(*plan,tick):action;
			// Guardian retains the original action semantics.
			if(!plan && tick>2)a.jump=0;
			if(reaction!=Observed)
			{
				// Model evasion by the selected opponent even when a closer tee threatens us.
				auto *enemy=combat && reaction!=Counter ? target : m_Sim.GetCharacterById(threatId);
				if(!enemy && combat)enemy=target;
				if(enemy && !Allied(enemy->GetCid()))React(*enemy,*self,reaction,tick);
			}
			const int currentFire=tick==0?fire:self->AvoidFire();
			auto in=Input(m_Sim,*self,target,a,currentFire,guardian,ownerId,rescue);
			self->OnDirectInput(&in);
			++m_Sim.m_GameTick;
			self->OnPredictedInput(&in);
			m_Sim.Tick();
			self=m_Sim.GetCharacterById(selfId);
			target=m_Sim.GetCharacterById(targetId);
			if(!self || (guardian && rescue && !target))return {-20000.f,true};
			if(intercept && target)
			{
				// First predicted crossing of the expanding hook front in the copied world.
				const float reach=CCharacterCore::PhysicalSize()*1.5f+(tick+1)*(float)self->Core()->m_Tuning.m_HookFireSpeed;
				if(length(*intercept)<0.01f && distance(start,target->GetPos())<=reach)
					*intercept=target->GetPos()-start;
			}
			const int held=self->Core()->HookedPlayer();
			if(held>=0 && ((guardian && (!rescue || held!=targetId)) ||
				dummy_ai::ProtectedHook(held,targetId,rescue,Allied(held))))
				return {-1e9f,true};
			hooked|=held>=0 && held==targetId;
			if(Frozen(*self)||self->GameLayerClipped(self->GetPos())||TileRisk(*m_Sim.Collision(),self->GetPos()))
				return {-20000.f+tick*100.f,true};
			if(g_Config.m_ClAvoidDummySelfDefense && (tick%4==0 || tick+1==horizon))
			{
				safetyCost+=std::max(0.f,80.f-FreezeDistance(*m_Sim.Collision(),self->GetPos()))*0.45f;
				if(RiskSoon(m_Sim,*self,3))safetyCost+=180.f;
			}
			if(freezeIntel && target && tick%3==2)
			{
				const float remaining=FreezeDistance(*m_Sim.Collision(),target->GetPos());
				pushProgress+=std::clamp(initialHazard-remaining,-64.f,64.f);
				closestHazard=std::min(closestHazard,remaining);
			}
			
			if(target && combat)
			{
				if(dummy_ai::SampleFreeze(*m_Sim.Collision(),*target).Inside())++insideTicks;
				else insideTicks=0;
			}
			if(target && guardian && rescue)
			{
				if(target->GameLayerClipped(target->GetPos()))return {-20000.f,true};
				if(!Frozen(*target) && !TileRisk(*m_Sim.Collision(),target->GetPos()))++safeRescueTicks;
				else safeRescueTicks=0;
			}
		}
		if(m_Sim.m_AvoidAmbiguous)return {-15000.f,true};
		if(combat && target)
		{
			if(insideTicks>0)
			{
				reward=1800.f+std::min(insideTicks,12)*120.f;
				if(!NeedsReturn(*m_Sim.Collision(),*target))reward+=2600.f;
				reward-=length(target->Core()->m_Vel)*22.f;
			}
			else if(Frozen(*target))reward=dummy_ai::IntermediateFreezeReward(initialFrozen);
			else if(initialFrozen && target->m_FreezeTime==0)reward=-120.f;
		}
		float score=reward-safetyCost;
		const auto pos=self->GetPos();
		if(target)
		{
			const auto dest=target->GetPos();
			const float dist=distance(pos,dest);
			if(guardian && !rescue)
				score-=std::abs(dist-follow)*2.f+length(self->Core()->m_Vel)*2.f;
			else if(guardian)
			{
				score+=FreezeDistance(*m_Sim.Collision(),dest)*5.f-dist*0.7f+(hooked?40.f:0.f);
				if(safeRescueTicks>=3 && !RiskSoon(m_Sim,*target,5))score+=initialFrozen?4000.f:1000.f;
				if(!Frozen(*target) && RiskSoon(m_Sim,*target,5))score-=500.f;
			}
			else if(combat)
			{
				score-=dist*(0.6f+aggression*0.7f);
				if(navigation || dist<112.f)
				{
					auto &map=*m_Sim.Collision();
					if(map.IntersectLine(pos,dest,nullptr,nullptr))score-=65.f;
					int exits=0;
					for(float dx:{-32.f,32.f})
					{
						const vec2 step=pos+vec2(dx,0.f);
						if(!TileRisk(map,step) && !map.TestBox(step,CCharacterCore::PhysicalSizeVec2()))++exits;
					}
					if(!exits)score-=48.f;
				}
				if(freezeIntel)
				{
					vec2 nearest=dest;
					const float finalHazard=FreezeDistance(*m_Sim.Collision(),dest,&nearest);
					if(finalHazard<192.f && finalHazard>1.f && dist>1.f && !insideTicks)
						score+=dot(normalize(nearest-dest),normalize(dest-pos))*45.f;
					// Keep a good push even if the target passes through a narrow strip.
					score+=(initialHazard-closestHazard)*2.f+pushProgress*9.f/horizon;
					const float coast=FreezeDistance(*m_Sim.Collision(),dest+target->Core()->m_Vel*3.f);
					score+=std::clamp(finalHazard-coast,-40.f,40.f)*2.f;
					score+=(initialHazard-finalHazard)*(3.f+3.f*aggression)-finalHazard;
				}
				if(navigation)score+=(distance(start,waypoint)-distance(pos,waypoint))*0.9f;
				if(hooked && !freezeIntel)score+=30.f;
				// Favor controllable positions, especially when aggression is low.
				score-=std::max(0.f,64.f-FreezeDistance(*m_Sim.Collision(),pos))*(1.4f-aggression*0.7f);
			}
			else
				score-=FreezeDistance(*m_Sim.Collision(),dest)*4.f+dist*0.8f-(hooked?35.f:0.f);
		}
		else score-=distance(pos,start)*2.f+length(self->Core()->m_Vel);
		if(guardian && navigation)score+=(distance(start,waypoint)-distance(pos,waypoint))*(rescue?1.2f:3.f);
		score-=action.jump*2.f+action.hook*1.f+action.swing*2.f;
		return {score,true};
	}
CNetObj_PlayerInput CombatStep(CGameWorld &world,CCharacter &self,CCharacter *target,
		int ownerId,CNetObj_PlayerInput previous,float frame,int task,bool rescue,int threatId)
	{
		const int tick=world.GameTick(),id=self.GetCid(),targetId=target?target->GetCid():-1;
		const bool adaptive=g_Config.m_ClAvoidDummyAdaptive;
		const bool busy=frame>(adaptive?0.0185f:0.025f);
		for(auto &area:m_Nearby)area.count=-1;
		const int power=std::clamp(g_Config.m_ClAvoidDummyPower,0,2);
		const bool guardian=task==dummy_ai::Guardian;
		auto *threat=world.GetCharacterById(threatId);
		const bool danger=g_Config.m_ClAvoidDummySelfDefense && (RiskSoon(world,self,6) ||
			(threat && (threat->Core()->HookedPlayer()==id || distance(threat->GetPos(),self.GetPos())<120.f)));
		const bool returning=!guardian && target && NeedsReturn(*world.Collision(),*target);
		if(!target && !danger && threatId<0 && self.Core()->m_HookState==HOOK_IDLE &&
			length(self.Core()->m_Vel)<0.1f && !RiskSoon(world,self,12))
		{
			m_CombatTick=m_ObserveTick=m_LastTarget=-1;
			m_Status="GUARD";
			return Input(world,self,nullptr,Action{},previous.m_Fire,false,ownerId);
		}
		const int interval=(returning || danger || rescue || (target && distance(self.GetPos(),target->GetPos())<80.f))?1:adaptive&&busy?3:power==2?1:2;
		const auto pos=self.GetPos();
		const vec2 delta=target?target->GetPos()-pos:vec2(0,-1);
		// Online, bounded session adaptation from observed progress only.
		// It is not a trained neural network and can be reset on disconnect.
		const bool combatLearning=!guardian && target && g_Config.m_ClAvoidDummyLearning;
		if(combatLearning)
		{
			auto &profile=m_Profiles[targetId];
			if(tick<profile.tick || tick-profile.tick>150)m_Learned[targetId]={};
			profile.Update(*target,tick);
		}
		const bool inside=target && dummy_ai::SampleFreeze(*world.Collision(),*target).Inside();
		const float hazard=target && g_Config.m_ClAvoidDummyFreezeIntel?FreezeDistance(*world.Collision(),target->GetPos()):0.f;
		if(combatLearning && m_LastMode==task && targetId==m_ObserveId && tick>m_ObserveTick && tick-m_ObserveTick<=4)
		{
			const float progress=std::clamp(m_LastHazard-hazard,-16.f,16.f);
			float gain=progress*2.f+std::clamp(m_ObserveDistance-length(delta),-6.f,6.f)*0.25f;
			if(inside && !m_WasInside)gain+=100.f;
			if(!inside && m_WasInside)gain-=90.f;
			if(Frozen(*target) && !m_ObserveFrozen && !inside)gain+=12.f; // intermediate progress, not a completed result
			if(!Frozen(*target) && m_ObserveFrozen)gain-=40.f;
			m_Learned[targetId][m_ObservedKind]=dummy_ai::Learn(m_Learned[targetId][m_ObservedKind],gain);
		}
		if(tick!=m_ObserveTick || targetId!=m_ObserveId)
		{
			m_ObserveTick=tick;m_ObserveId=targetId;
			m_ObserveDistance=length(delta);m_ObserveFrozen=target&&Frozen(*target);
			m_LastHazard=hazard;m_WasInside=inside;
		}
		if(m_CombatTick<0 || tick<m_CombatTick || tick-m_CombatTick>=interval ||
			(combatLearning && m_Profiles[targetId].lastJump==tick && m_CombatTick!=tick) ||
			m_LastTarget!=targetId || m_LastMode!=task || m_LastRescue!=rescue || m_LastThreat!=threatId || m_LastDanger!=danger || m_CombatPower!=power)
		{
			int budget=std::clamp(g_Config.m_ClAvoidDummyBudget,500,6000);
			if(adaptive)
			{
				const bool urgent=danger || rescue || returning;
				const int ceiling=busy?(urgent?1150:800):(urgent?1850:1450);
				budget=std::min(budget,ceiling);
			}
			const auto start=Clock::now();
			const auto deadline=std::min(m_End,start+std::chrono::microseconds(budget));
			const bool predict=g_Config.m_ClAvoidDummyCombatPredict && (!guardian || threatId>=0);
			const bool counter=g_Config.m_ClAvoidDummyCounter && (!guardian || threatId>=0);
			const Profile cold{};
			const auto &profile=combatLearning?m_Profiles[targetId]:cold;
			const Forecast forecast=profile.Predict(tick,predict,counter,!guardian && power>0 && !busy && profile.quiet<0.5f);
			const bool uncertain=forecast.count>=3 && forecast.paths[0].probability<0.6f;
			const auto seedDeadline=start+(deadline-start)*(uncertain?38:45)/100;
			int horizon=dummy_ai::CombatHorizon(guardian?g_Config.m_ClAvoidDummyHorizon:g_Config.m_ClAvoidDummyCombatHorizon,power,busy,adaptive);
			if(adaptive && !busy)horizon=std::min(horizon,frame>0.013f?32:24);
			if(!guardian && adaptive && forecast.count>=3)
				horizon=std::min(horizon,forecast.count==4?20:24);
			const int shortH=std::min(horizon,power==0?6:power==2 && !busy && !guardian?12:8);
			const float gap=length(delta);
			if(m_ProgressTarget!=targetId || m_ProgressTick<0 || tick<m_ProgressTick ||
				(gap>96.f && gap<m_BestGap-12.f) || hazard<m_BestHazard-8.f || inside ||
				task!=m_LastMode || rescue!=m_LastRescue)
			{
				m_ProgressTick=tick;
				m_ProgressTarget=targetId;
				m_BestGap=gap;
				m_BestHazard=hazard;
			}
			const bool stalled=target && (rescue || !guardian) && tick-m_ProgressTick>=20 && g_Config.m_ClAvoidDummyNavigation;
			const int strategy=stalled?1+((tick-m_ProgressTick-20)/12)%3:0;
			const bool nav=target&&g_Config.m_ClAvoidDummyNavigation &&
				((stalled && strategy==3) || world.Collision()->IntersectLine(pos,target->GetPos(),nullptr,nullptr) ||
				(length(delta)>0.01f && TileRisk(*world.Collision(),pos+normalize(delta)*48.f)));
			vec2 waypoint=pos;
			if(nav && Clock::now()<deadline)
			{
				auto &map=*world.Collision();
				const vec2 goal=target->GetPos();
				if(m_RouteTarget==targetId && tick>=m_RouteTick && tick-m_RouteTick<4 &&
					distance(pos,m_RouteStart)<32.f && distance(goal,m_RouteGoal)<48.f &&
					distance(pos,m_RoutePoint)>20.f && !TileRisk(map,m_RoutePoint) &&
					!map.IntersectLine(pos,m_RoutePoint,nullptr,nullptr))
					waypoint=m_RoutePoint;
				else
				{
					vec2 destination=goal;
					// Prefer the newest visible point on the owner's recent route.
					if(guardian && targetId==ownerId && tick-m_TrailTick<24)
					{
						for(int i=0;i<m_TrailSize && Clock::now()<deadline;++i)
						{
							const vec2 point=m_Trail[(m_TrailHead+63-i)%64];
							if(distance(point,pos)<40.f || distance(point,pos)>320.f ||
								map.IntersectLine(pos,point,nullptr,nullptr) || TileRisk(map,point))continue;
							destination=point;
							break;
						}
					}
					waypoint=Navigation(map,pos,destination);
					m_RouteTarget=targetId;
					m_RouteTick=tick;
					m_RouteStart=pos;
					m_RouteGoal=goal;
					m_RoutePoint=waypoint;
				}
			}
			const vec2 route=nav?waypoint-pos:delta;
			const int toward=route.x>4.f?1:route.x<-4.f?-1:0;
			const int desired=guardian&&!rescue&&target&&!nav?dummy_ai::FollowDirection(delta.x,self.Core()->m_Vel.x,m_Follow):toward;
			const int brake=self.Core()->m_Vel.x>1.f?-1:self.Core()->m_Vel.x<-1.f?1:0;
			const float hookSpeed=std::max(1.f,(float)self.Core()->m_Tuning.m_HookFireSpeed);
			vec2 lead=delta;
			const bool moving=target && (target->AvoidInput().m_Direction || length(target->Core()->m_Vel)>0.5f || target->Core()->m_HookState!=HOOK_IDLE);
			if(target && moving && predict && !guardian && !nav)
			{
				const auto interceptDeadline=start+(deadline-start)/8;
				vec2 crossing{};
				const Action pursue{toward,0,0,false,delta};
				const CombatPlan approach{pursue,{},101,3};
				const auto path=Trial(world,id,targetId,ownerId,task,rescue,pursue,std::min(shortH,8),
					m_Follow,previous.m_Fire,interceptDeadline,&approach,Observed,pos,false,threatId,&crossing);
				if(path.complete && path.score>-10000.f && length(crossing)>0.01f)lead=crossing;
			}
			else if(target && moving)
				lead+=target->Core()->m_Vel*std::clamp((length(delta)-42.f)/hookSpeed,0.f,10.f);
			std::array<CombatPlan,80> candidates{};
			int n=0;
			auto add=[&](Action a,int kind,Action b=Action{},int split=101)
			{
				auto same=[](const Action &x,const Action &y){
					return x.dir==y.dir && x.jump==y.jump && x.hook==y.hook && x.swing==y.swing &&
						(!(x.hook || x.swing) || x.aim==y.aim);
				};
				for(int i=0;i<n;++i)
				{
					const auto &old=candidates[i];
					if(old.split==split && same(old.first,a) && (split==101 || same(old.second,b)))return;
				}
				if(n<(int)candidates.size())candidates[n++]={a,b,split,kind};
			};
			const Action stop{0,0,0,false,lead};
			add(stop,0);
			// Give the retained prefix a seed even on low budgets. Revalidate it every tick.
			int continuation=-1;
			const int age=tick-m_CombatTick;
			if(target && m_CombatTick>=0 && age>0 && age<=3 && m_LastTarget==targetId &&
				m_LastMode==task && m_LastRescue==rescue && !stalled && m_LastDanger==danger &&
				(m_Combat.split==101 || g_Config.m_ClAvoidDummyCombo))
			{
				CombatPlan tail{At(m_Combat,age),{},101,m_Combat.kind};
				tail.Append(m_Combat.split-age,m_Combat.second);
				for(size_t i=0;i<m_Combat.starts.size() && m_Combat.starts[i]<101;++i)
					tail.Append(m_Combat.starts[i]-age,m_Combat.extra[i]);
				if(tail.first.hook && tail.first.swing)tail.first.aim=lead;
				if(tail.first.hook || tail.first.swing || tail.first.jump || tail.first.dir || tail.split<101)
				{
					continuation=n;
					candidates[n++]=tail;
				}
			}
			if(stalled)
			{
				const int side=toward?toward:(delta.x<0?-1:1);
				if(strategy==1)add({side,1,1,false,vec2(side*0.55f,-1.f)},3);
				if(strategy==2 && g_Config.m_ClAvoidDummyCombo)
					add({-side,1,0,false,route},3,{side,0,1,false,lead},3);
				if(strategy==3)add({side,0,0,!guardian,delta},3);
			}
			if(target && !guardian && g_Config.m_ClAvoidDummyCombatPredict &&
				(target->Core()->m_Vel.y<-2.f || target->Core()->m_HookState==HOOK_GRABBED ||
				(combatLearning && m_Profiles[targetId].lastJump>=0 && tick-m_Profiles[targetId].lastJump<18)))
			{
				const vec2 intercept=lead;
				add({toward,1,1,true,intercept},1);
				if(g_Config.m_ClAvoidDummyCombo)
				{
					// Test a delayed jump on crossing trajectories as well as immediate pursuit.
					const int delay=std::clamp(int(gap/(6.f+std::abs(target->Core()->m_Vel.x))),1,6);
					add({toward,0,0,true,delta},4,{toward,1,0,true,delta},delay);
					add({0,1,0,true,delta},4,{toward,0,0,true,delta},2);
					add({brake,0,1,false,intercept},4,{toward,1,0,true,delta},2);
				}
				if(g_Config.m_ClAvoidDummyCombo)
					add({toward,0,0,false,delta},4,{toward,1,1,true,intercept},2);
			}
			if(target && !guardian && g_Config.m_ClAvoidDummyFreezeIntel)
			{
				vec2 point=target->GetPos();
				const float remaining=FreezeDistance(*world.Collision(),point,&point);
				const vec2 push=point-target->GetPos();
				if(remaining<192.f && length(push)>0.1f)
				{
					const int side=push.x>4.f?1:push.x<-4.f?-1:0;
					const bool behind=dot(push,delta)>0.f;
					if(behind)
					{
						if(g_Config.m_ClAvoidDummyCombo && toward)
						{
							// Pursue to contact, then release the hook and brake before the strip.
							const float closing=std::max(5.f,10.f-toward*target->Core()->m_Vel.x);
							const int contact=std::clamp(int((gap-42.f)/closing)+1,1,shortH-1);
							add({toward,0,0,true,delta},4,{-toward,0,0,true,delta},contact);
							add({toward,0,0,true,delta},4,{0,0,0,true,delta},contact);
						}
						add({toward,0,0,true,delta},2);
						add({0,0,0,true,delta},2);
						if(g_Config.m_ClAvoidDummyCombo)
							add({toward,0,0,false,delta},4,{brake,0,0,true,delta},std::clamp(int(gap/12.f)-3,1,7));
					}
					else
					{
						add({side,0,1,false,lead},1);
						add({toward,1,0,false,route},3);
						if(g_Config.m_ClAvoidDummyCombo)
							add({side,0,1,false,lead},4,{brake,0,0,false,delta},std::clamp(int(remaining/10.f),2,8));
					}
				}
			}
			if(target && !guardian)
			{
				add({toward,0,0,true,delta},2);
				add({toward,1,0,true,delta},2);
			}
			if(danger)
			{
				add({brake,0,0,false,lead},0);
				add({brake,1,0,false,lead},0);
				add({brake,1,1,false,vec2(brake*0.6f,-1.f)},0);
				add({-brake,1,0,false,lead},0);
				add({0,0,1,false,vec2(0,-1)},0);
			}

			if(target && !guardian && g_Config.m_ClAvoidDummyFreezeIntel && !nav && length(delta)>1.f)
			{
				const vec2 ahead=target->GetPos()+normalize(delta)*64.f;
				const float gapToFreeze=FreezeDistance(*world.Collision(),target->GetPos());
				if(FreezeDistance(*world.Collision(),ahead)<gapToFreeze)
				{
					// Keep the lane open after contact, without pulling the opponent back.
					add({0,0,0,true,delta},2);
					add({brake,0,0,true,delta},2);
					if(g_Config.m_ClAvoidDummyCombo)
						add({toward,0,0,true,delta},4,{0,0,0,false,delta},2);
				}
			}

			if(nav && route.y<-15.f)
			{
				add({toward,1,0,false,route},3);
				add({toward,1,1,false,vec2(toward*0.45f,-1.f)},3);
			}
			if(target && guardian)
			{
				if(rescue && !danger)
				{
					add({-toward,0,1,true,lead},1);
					add({toward,0,0,true,delta},2);
				}
				add({desired,0,0,false,route},3);
				add({desired,1,0,false,route},3);
				if(rescue)
				{
					add({-toward,0,1,true,lead},1);
					add({toward,0,0,true,delta},2);
					if(g_Config.m_ClAvoidDummyCombo)
					{
						const int pullTicks=std::clamp((int)(length(delta)/70.f)+2,2,7);
						add({-toward,0,1,false,lead},4,{brake,0,0,true,delta},pullTicks);
					}
					add({0,0,1,true,lead},1);
					add({toward,1,1,true,lead},1);
					if(g_Config.m_ClAvoidDummyCombo)
					{
						add({toward,0,1,false,lead},4,{-toward,1,1,true,delta},3);
						add({toward,0,0,true,delta},4,{-toward,1,0,false,route},4);
					}
				}
				for(int dir:{desired,-desired,0})
				{
					add({dir,0,0,false,route},3);
					add({dir,1,1,false,vec2(dir*0.7f,-1.f)},3);
				}
			}
			else if(target)
			{
				// Test useful attack and mobility families early, not only
				// after a long series of nearly identical neutral rollouts.
				add({toward,0,1,true,lead},1);
				add({toward,0,0,true,delta},2);
				if(g_Config.m_ClAvoidDummyCombo)
				{
					const int contact=std::clamp((int)(length(delta)/80.f)+1,2,6);
					add({toward,0,1,true,lead},4,{brake,0,0,true,delta},contact);
				}
				add({toward,1,1,true,lead},1);
				add({-toward,0,1,true,lead},1);
				add({toward,0,0,false,route},3);
				add({toward,1,0,false,route},3);
				if(g_Config.m_ClAvoidDummyCombo)
				{
					add({toward,0,1,false,lead},4,{-toward,0,1,true,delta},3);
					add({toward,1,0,false,route},4,{toward,0,1,true,lead},3);
					add({-toward,0,1,true,lead},4,{toward,1,0,true,delta},4);
					add({toward,0,1,true,lead},4,{0,0,0,true,delta},4);
					add({toward,0,0,true,delta},4,{-toward,1,1,true,lead},3);
				}
				for(int dir:{toward,-toward,0})
				{
					add({dir,1,1,false,vec2(dir*0.8f,-1.f)},3);
					add({dir,0,1,false,lead},1);
					add({dir,1,0,true,delta},2);
				}

			}
			else
				add({self.Core()->m_Vel.x>1.f?-1:self.Core()->m_Vel.x<-1.f?1:0,0,0,false,lead},0);
			struct Ranked {int index=-1;float score=-1e30f;};
			std::array<Ranked,16> top{};
			const int seedLimit=power==0?8:adaptive && busy?10:power==1?16:24;
			auto preference=[&](int index,int kind){
				const float learned=combatLearning?m_Learned[targetId][kind]:0.f;
				const float stability=index==continuation && !danger && !rescue?1.5f:0.f;
				const float retry=stalled && kind==m_ObservedKind?12.f:0.f;
				return learned+stability-retry;
			};
			int completed=0,escapeIndex=-1;
			float escapeScore=-1e30f;
			for(int i=0;i<n && i<seedLimit;++i)
			{
				const auto &candidate=candidates[i];
				const auto result=Trial(world,id,targetId,ownerId,task,rescue,candidate.first,
					shortH,m_Follow,previous.m_Fire,i==0?deadline:seedDeadline,&candidate,Observed,waypoint,nav,threatId);
				if(!result.complete)break;
				++completed;
				if(result.score<=-10000.f)
				{
					if(!candidate.first.swing && !candidate.second.swing && result.score>-30000.f && result.score>escapeScore)
					{escapeScore=result.score;escapeIndex=i;}
					continue;
				}
				Ranked r{i,result.score+preference(i,candidate.kind)};
				for(auto &slot:top)if(r.score>slot.score)std::swap(r,slot);
			}
			// Expand surviving prefixes at successive decision points on the same short horizon.
			// Use measured rollout cost to leave room for at least one full reaction set.
			const auto elapsed=Clock::now()-start;
			const auto perSeed=elapsed/std::max(1,completed);
			const int reserve=uncertain?48:37;
			const auto branchDeadline=start+(deadline-start)*(100-reserve)/100;
			const int widthCap=power==2?(adaptive?6:16):4;
			const int affordable=(int)((branchDeadline-Clock::now())/std::max(perSeed,Clock::duration(1)));
			const int width=std::clamp(affordable/3,1,widthCap);
			if(target && power>0 && g_Config.m_ClAvoidDummyCombo && !(adaptive && busy))
			{
				for(int split:{2,4,6,8,10})
				{
					if(split>=shortH || Clock::now()>=branchDeadline)break;
					const auto parents=top;
					std::array<bool,16> visited{};
					std::array<bool,5> expanded{};
					int visits=0;
					// Expand distinct action families before trying siblings.
					for(int pass=0;pass<2 && visits<width;++pass)
					for(int j=0;j<(int)parents.size() && visits<width;++j)
					{
						if(parents[j].index<0 || Clock::now()>=branchDeadline)break;
						const auto parent=candidates[parents[j].index];
						if(parent.split!=101 && parent.split>=split)continue;
						if(pass==0 && expanded[parent.kind])continue;
						if(visited[j])continue;
						visited[j]=true;
						expanded[parent.kind]=true;
						++visits;
						const auto prefix=At(parent,split-1);
						const bool interact=!guardian || rescue;
						const Action release{prefix.dir?-prefix.dir:brake,0,0,interact,delta};
						const Action engage{rescue?-toward:desired,0,1,interact,interact?lead:vec2(0,-1)};
						for(const auto &move:{release,engage})
						{
							if(n>=(int)candidates.size() || Clock::now()>=branchDeadline)break;
							if(!move.jump && !prefix.jump && prefix.dir==move.dir && prefix.hook==move.hook &&
								prefix.swing==move.swing && (!(move.hook || move.swing) || prefix.aim==move.aim))
								continue;
							CombatPlan child=parent;
							if(!child.Append(split,move))continue;
							const auto result=Trial(world,id,targetId,ownerId,task,rescue,child.first,
								shortH,m_Follow,previous.m_Fire,branchDeadline,&child,Observed,waypoint,nav,threatId);
							if(!result.complete || result.score<=-10000.f)continue;
							const float score=result.score+preference(n,child.kind);
							if(score<=parents[j].score)continue;
							candidates[n]=child;
							Ranked branch{n++,score};
							for(auto &slot:top)if(branch.score>slot.score)std::swap(branch,slot);
						}
					}
				}
			}
			CombatPlan chosen=top[0].index>=0?candidates[top[0].index]:CombatPlan{};
			float best=-1e30f;
			int verified=0;
			std::array<bool,80> rejected{};
			// No mixing short and long scores. Only completed equal-horizon
			// reaction sets compete with one another.
			m_VerifiedBranches=0;
			for(int i=0;i<(power==0?2:power==1?3:4);++i)
			{
				if(top[i].index<0 || Clock::now()>=deadline)break;
				const auto &candidate=candidates[top[i].index];
				auto run=[&](Reaction r){return Trial(world,id,targetId,ownerId,task,rescue,
					candidate.first,horizon,m_Follow,previous.m_Fire,deadline,&candidate,r,waypoint,nav,threatId);};
				std::array<float,4> scores{};
				int finished=0;
				for(int j=0;j<forecast.count;++j)
				{
					const auto result=run(forecast.paths[j].reaction);
					if(!result.complete)break;
					if(result.score<=-10000.f)
					{
						rejected[top[i].index]=true;
						break;
					}
					scores[j]=result.score;
					++finished;
				}
				if(rejected[top[i].index])continue;
				if(finished!=forecast.count)break;
				++verified;
				m_VerifiedBranches=forecast.count;
				const float score=forecast.Robust(scores)+preference(top[i].index,candidate.kind);
				if(score>best){best=score;chosen=candidate;}
			}
			// A rejected long result must never become the quick fallback.
			// Partial reaction sets are not evidence of long-horizon safety.
			if(!verified)
			{
				chosen=escapeIndex>=0?candidates[escapeIndex]:CombatPlan{};
				for(const auto &slot:top)
					if(slot.index>=0 && !rejected[slot.index]){chosen=candidates[slot.index];break;}
			}
			m_Sim.Clear();
			m_Combat=chosen;m_CombatTick=tick;m_CombatPower=power;
			m_LastTarget=targetId;m_LastMode=task;m_LastRescue=rescue;m_LastThreat=threatId;m_LastDanger=danger;
			m_ObservedKind=chosen.kind;
			m_Status=danger?"DEFEND":returning?"RETURN TO FREEZE":guardian?(rescue?"RESCUE":"FOLLOW"):!target?"GUARD":verified?"ATTACK: verified":completed?"ATTACK: quick":"ATTACK: budget";
		}
		Action a=At(m_Combat,std::max(0,tick-m_CombatTick));
		auto in=Input(world,self,target,a,previous.m_Fire,guardian,ownerId,rescue);
		if(in.m_Fire!=previous.m_Fire)m_LastFireTick=tick;
		return in;
	}
public:
	static std::array<int,dummy_ai::Slots> AssignRescue(CGameWorld &world,
		const std::array<int,dummy_ai::Slots> &ids,const std::array<bool,dummy_ai::Slots> &canHelp,
		const std::array<bool,MAX_CLIENTS> &allowed)
	{
		std::array<std::array<float,MAX_CLIENTS>,dummy_ai::Slots> cost;
		for(auto &row:cost)row.fill(1e30f);
		if(world.Collision())
		for(int i=0;i<MAX_CLIENTS;++i)
		{
			if(!allowed[i])continue;
			auto *p=world.GetCharacterById(i);
			if(!p)continue;
			const bool frozen=Frozen(*p);
			if(!frozen && !(g_Config.m_ClAvoidDummyPredictRescue &&
				(TileRisk(*world.Collision(),p->GetPos()) || RiskSoon(world,*p,8))))continue;
			for(int s=0;s<dummy_ai::Slots;++s)
			{
				if(!canHelp[s] || ids[s]<0 || ids[s]==i)continue;
				auto *helper=world.GetCharacterById(ids[s]);
				if(!helper || Frozen(*helper) || !helper->CanCollide(i))continue;
				const float d=distance(helper->GetPos(),p->GetPos());
				if(d<=g_Config.m_ClAvoidDummyRange)
					cost[s][i]=d+(frozen?0.f:4096.f)-(i==ids[0]?2048.f:0.f);
			}
		}
		return dummy_ai::Assign(cost);
	}
	const char *Status()const{return m_Status;}
	void Identity(int id,const char *name)
	{
		if(id<0 || id>=MAX_CLIENTS || std::strcmp(m_Names[id].data(),name)==0)return;
		std::snprintf(m_Names[id].data(),m_Names[id].size(),"%s",name);
		m_Profiles[id]={};
		m_Learned[id]={};
		if(m_ObserveId==id)m_ObserveId=m_ObserveTick=-1;
		if(m_RescueId==id)m_RescueId=m_SafeSince=-1;
		if(m_LastTarget==id || m_LastThreat==id)m_CombatTick=m_ProgressTick=m_RouteTick=-1;
		if(m_Owner==id){m_TrailSize=0;m_TrailTick=-1;}
	}
	int VerifiedBranches() const{return m_VerifiedBranches;}
	int LastJump(int id)const{return id>=0 && id<MAX_CLIENTS?m_Profiles[id].lastJump:-1;}
	bool Owned()const{return m_Owned;}
	void Reset(){m_Sim.Clear();m_LastTick=m_LastTarget=-1;m_LastMode=0;m_Action={};m_Status="Off";m_Owned=false;m_Combat={};m_Learned={};m_Profiles={};m_Names={};m_TrailTick=m_Owner=m_RouteTick=-1;m_TrailSize=m_TrailHead=0;m_ProgressTick=m_ProgressTarget=-1;m_CombatTick=m_ObserveTick=m_LastFireTick=m_ObserveId=-1;m_CombatPower=-1;m_ObservedKind=0;m_ObserveDistance=m_LastHazard=0.f;m_WasInside=m_ObserveFrozen=false;m_VerifiedBranches=0;m_Allies.fill(false);m_LastThreat=m_RescueId=m_SafeSince=-1;m_LastDanger=false;}
	static int Select(CGameWorld &world,int selfId,int ownerId,int mode,const std::array<bool,MAX_CLIENTS>&allowed,float range,int current=-1)
	{
		auto *self=world.GetCharacterById(selfId);
		if(!self)return -1;
		int best=-1;
		float score=1e30f;
		for(int id=0;id<MAX_CLIENTS;++id)
		{
			auto *p=world.GetCharacterById(id);
			if(!p || !self->CanCollide(id) || !dummy_ai::Eligible(mode,id,ownerId,selfId,allowed[id],Frozen(*p),mode!=dummy_ai::Guardian && NeedsReturn(*world.Collision(),*p)))continue;
			const float d=distance(self->GetPos(),p->GetPos());
			if(d>range)continue;
			const bool blocked=mode==dummy_ai::Aggressive && world.Collision()->IntersectLine(self->GetPos(),p->GetPos(),nullptr,nullptr);
			if(blocked && !g_Config.m_ClAvoidDummyNavigation)continue;
			float rank=d;
			if(mode==dummy_ai::Guardian && id==ownerId)rank-=range+1.f;
			if(mode==dummy_ai::Aggressive)
			{
				Neighborhood area;
				const auto future=p->GetPos()+p->Core()->m_Vel*4.f;
				const float closing=distance(self->GetPos()+self->Core()->m_Vel*4.f,future);
				const float hazard=g_Config.m_ClAvoidDummyFreezeIntel?
					std::min(DistanceToFreeze(*world.Collision(),p->GetPos(),nullptr,area),DistanceToFreeze(*world.Collision(),future,nullptr,area)):0.f;
				rank=dummy_ai::TargetRank(d,closing,hazard,blocked,id==current);
				if(p->m_FreezeTime>0)rank-=120.f+std::max(0,50-p->m_FreezeTime)*2.f;
			}
			if(rank<score){score=rank;best=id;}
		}
		return best;
	}
	CNetObj_PlayerInput Step(CGameWorld &world,int selfId,int ownerId,int mode,
		const std::array<bool,MAX_CLIENTS>&allowed,CNetObj_PlayerInput previous,float frame,CAiBudget *budget=nullptr,
		bool followMain=false,bool reserveAvoid=true,int maxUs=0,int assigned=-2,int follow=0,
		const std::array<int,dummy_ai::Slots> *group=nullptr)
	{
		m_Follow=follow>0?follow:g_Config.m_ClAvoidDummyFollow;
		CAiBudget::Scope charge(budget,CAiBudget::Dummy,world.GameTick(),frame,reserveAvoid && g_Config.m_ClAvoid!=0);
		m_End=charge.Deadline();
		if(maxUs>0)m_End=std::min(m_End,Clock::now()+std::chrono::microseconds(maxUs));
		m_VerifiedBranches=0;
		m_Owned=true;
		CNetObj_PlayerInput neutral{};
		neutral.m_PlayerFlags=PLAYERFLAG_PLAYING;neutral.m_TargetY=-1;
		neutral.m_Fire=dummy_ai::Fire(previous.m_Fire,false,INPUT_STATE_MASK);
		auto *self=world.GetCharacterById(selfId);
		if(!self || !world.GetCharacterById(ownerId) || !world.Collision() || mode==dummy_ai::Off)
		{
			m_CombatTick=m_ObserveTick=m_RescueId=m_SafeSince=-1;
			m_Status="Waiting";
			return neutral;
		}
		if(Frozen(*self))
		{
			if(m_CombatTick>=0 && m_LastMode==dummy_ai::Aggressive && m_ObserveId>=0 && g_Config.m_ClAvoidDummyLearning)
				m_Learned[m_ObserveId][m_ObservedKind]=dummy_ai::Learn(m_Learned[m_ObserveId][m_ObservedKind],-120.f);
			m_Status="Frozen";m_LastTick=m_CombatTick=m_ObserveTick=-1;
			return neutral;
		}
		if(m_Owner!=ownerId || world.GameTick()<m_TrailTick || world.GameTick()-m_TrailTick>20)
		{
			m_TrailSize=m_TrailHead=0;
			m_TrailTick=m_RouteTick=-1;
			m_Owner=ownerId;
		}
		auto *owner=world.GetCharacterById(ownerId);
		if(g_Config.m_ClAvoidDummyNavigation && !Frozen(*owner) && !TileRisk(*world.Collision(),owner->GetPos()) &&
			(m_TrailTick<0 || world.GameTick()-m_TrailTick>=3))
		{
			if(m_TrailSize && distance(m_Trail[(m_TrailHead+63)%64],owner->GetPos())>256.f)m_TrailSize=0;
			m_Trail[m_TrailHead]=owner->GetPos();
			m_TrailHead=(m_TrailHead+1)%64;
			m_TrailSize=std::min(64,m_TrailSize+1);
			m_TrailTick=world.GameTick();
		}
		m_Allies=allowed;
		if(ownerId>=0 && ownerId<MAX_CLIENTS)m_Allies[ownerId]=true;
		const float range=g_Config.m_ClAvoidDummyRange;
		const int tick=world.GameTick();
		if(tick<m_CombatTick)
		{
			m_RescueId=m_SafeSince=m_ObserveTick=m_LastFireTick=-1;
			m_Profiles={};
			m_Learned={};
		}
		int rescueId=-1;
		float rescueRank=1e30f;
		if(assigned>=0)rescueId=assigned;
		else if(assigned==-2 && dummy_ai::RescueEnabled(mode,g_Config.m_ClAvoidDummyAutoRescue))
		{
			for(int i=0;i<MAX_CLIENTS;++i)
			{
				auto *p=world.GetCharacterById(i);
				if(!p || i==selfId || !Allied(i) || !self->CanCollide(i))continue;
				const float d=distance(self->GetPos(),p->GetPos());
				if(d>range)continue;
				const bool frozen=Frozen(*p);
				const bool risk=g_Config.m_ClAvoidDummyPredictRescue && (TileRisk(*world.Collision(),p->GetPos()) || RiskSoon(world,*p,8));
				bool pending=i==m_RescueId;
				if(pending && !frozen && !risk)
				{
					if(m_SafeSince<0 || tick<m_SafeSince)m_SafeSince=tick;
					pending=tick-m_SafeSince<15;
				}
				else if(pending)m_SafeSince=-1;
				if(!frozen && !risk && !pending)continue;
				// A grace period must not outrank a teammate in immediate danger.
				const float verifyCost=(!frozen && !risk)?2.f*range+256.f:0.f;
				const float rank=verifyCost+d+(frozen?0.f:80.f)-(i==ownerId?range+100.f:0.f)-(pending?24.f:0.f);
				if(rank<rescueRank){rescueRank=rank;rescueId=i;}
			}
		}
		if(rescueId!=m_RescueId){m_RescueId=rescueId;m_SafeSince=-1;}
		const bool rescue=rescueId>=0;
		const int threat=Threat(world,*self);
		int task=mode==dummy_ai::Guardian||rescue?dummy_ai::Guardian:dummy_ai::Aggressive;
		int targetId=rescue?rescueId:task==dummy_ai::Guardian?ownerId:
			Select(world,selfId,ownerId,dummy_ai::Aggressive,allowed,range,m_LastMode==task?m_LastTarget:-1);
		if(!rescue && ownerId!=selfId && followMain &&
			(targetId<0 || distance(self->GetPos(),owner->GetPos())>m_Follow+128.f))
		{task=dummy_ai::Guardian;targetId=ownerId;}
		if(mode==dummy_ai::Hybrid && targetId<0 && ownerId!=selfId){task=dummy_ai::Guardian;targetId=ownerId;}
		if(group && g_Config.m_ClAvoidFormationSpacing>0 && !rescue && task==dummy_ai::Guardian && selfId!=ownerId)
		{
			for(int id:*group)
			{
				if(id<0 || id==selfId || id==ownerId)continue;
				auto *peer=world.GetCharacterById(id);
				if(!peer || distance(peer->GetPos(),self->GetPos())>g_Config.m_ClAvoidFormationSpacing)continue;
				m_Follow=std::clamp(m_Follow+(selfId<id?-1:1)*std::min(96,g_Config.m_ClAvoidFormationSpacing*3/5),64,860);
			}
		}
		const bool verify=rescue && m_SafeSince>=0;
		auto out=CombatStep(world,*self,world.GetCharacterById(targetId),ownerId,previous,frame,task,rescue&&!verify,threat);
		if(verify && !m_LastDanger)m_Status="RETREAT: verify";
		return out;
	}
};
