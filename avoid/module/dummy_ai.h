#pragma once
#include "dummy_logic.h"
#include "ai_budget.h"
#include "avoid.h"
#include <cstring>
#include "hammer_logic.h"
#include <array>
#include <chrono>
#include <engine/shared/config.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>
#include <game/mapitems.h>

class CDummyAI
{
	using Clock=std::chrono::steady_clock;
	enum Tactic { Reach=1, Feint=2, Punish=4, Roof=8 };
#ifdef LEGION_LEAGUE
	int m_Policy=0;
public:
	void SetLeaguePolicy(int mask){m_Policy=mask;}
private:
#else
	// Selected by offline league, seed 995071. Frozen for client builds.
	static constexpr int m_Policy=Feint|Roof;
#endif
	struct Action { int dir=0,jump=0,hook=0; bool swing=false; vec2 aim=vec2(0,-1); bool brakePull=false; };
	struct Evaluation { float score=-1e30f; bool complete=false,settled=false,alwaysFrozen=false; };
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
	float m_BestGap=0.f,m_BestHazard=192.f;
	int m_CombatTick=-1,m_ObserveTick=-1,m_LastFireTick=-1,m_ObserveId=-1;
	int m_ObservedKind=0,m_CombatPower=-1;
	int m_NextWeapon=0,m_PrevWeapon=0;
	float m_ObserveDistance=0.f,m_ObserveHazard=192.f;
	std::array<dummy_ai::FreezeWatch,MAX_CLIENTS> m_Watch{};
	enum Reaction { Observed, Evade, Counter, RunLeft, RunRight, DoubleJump, Anchor, Resist, Forecast, GroundReply };
	struct Profile : dummy_ai::Turn
	{
		float direction=0.f,jump=0.f,hook=0.f;
		int tick=-1,lastJump=-1,jumpCount=0,previousMask=0;
		float lastVy=0.f;
		int period=0,reverse=-1;
		int hookStart=-1,hookLength=0,hookPeriod=0;
		bool hooking=false,groundLane=false;
		void Update(CCharacter &p,int now)
		{
			if(tick==now)return;
			if(now<tick || now-tick>150)*this={};
			// A stale jump or an interrupted observation must not block a
			// grounded crossing for the rest of the session.
			if(lastJump>=0 && now-lastJump>64 && p.IsGrounded()){lastJump=-1;period=0;}
			if(tick>=0 && now-tick>3)
			{
				hookStart=lastJump=reverse=-1;
				hookPeriod=hookLength=period=0;
				hooking=groundLane=false;
			}
			const auto input=p.AvoidInput();
			if(input.m_Direction || input.m_Hook || input.m_Jump)groundLane=false;
			else if(p.IsGrounded() && length(p.Core()->m_Vel)<1.f)groundLane=true;
			if(input.m_Hook && !hooking)
			{
				const int dt=now-hookStart;
				hookPeriod=hookStart>=0 && dt>hookLength && hookLength>0 && dt<=64?dt:0;
				hookStart=now;
			}
			if(!input.m_Hook && hooking)hookLength=now-hookStart;
			hooking=input.m_Hook!=0;
			direction=direction*0.9f+input.m_Direction*0.1f;
			const auto *core=p.Core();
			const bool event=(core->m_TriggeredEvents & (COREEVENT_GROUND_JUMP|COREEVENT_AIR_JUMP))!=0;
			const bool edge=tick>=0 && now-tick<=3 && ((core->m_Jumped & ~previousMask & 3) ||
				core->m_JumpedTotal>jumpCount) && core->m_Vel.y<0.f && core->m_Vel.y<lastVy-1.f;
			if(event || edge)
			{
				if(lastJump>=0 && now-lastJump>=3 && now-lastJump<=64)
					period=now-lastJump;
				lastJump=now;
			}
			if(input.m_Direction*heading<0 && now-tick<=3)reverse=now;
			Observe(input.m_Direction,tick<0?1:now-tick);
			previousMask=core->m_Jumped;
			jumpCount=core->m_JumpedTotal;
			lastVy=core->m_Vel.y;
			jump=jump*0.92f+((event || edge)?0.25f:0.f);
			hook=hook*0.9f+(input.m_Hook?0.1f:0.f);
			tick=now;
		}
		bool Persistent()const{return heading && run>=12 && run>turnPeriod;}
		Reaction Likely(int now)const
		{
			if((period && now-lastJump<period) || (turnPeriod>=4 && run<=turnPeriod))return Forecast;
			if(hookPeriod && now-hookStart<hookPeriod)return Forecast;
			if(hook>0.4f)return Anchor;
			if((lastJump>=0 && now-lastJump<8) || jump>0.2f)return DoubleJump;
			if(std::abs(direction)>0.45f)return direction>0?RunRight:RunLeft;
			// No observation supports changing a stationary player's intent every three ticks.
			return Evade;
		}
	};
	std::array<Profile,MAX_CLIENTS> m_Profiles{};
	std::array<std::array<char,MAX_NAME_LENGTH>,MAX_CLIENTS> m_Names{};
	Clock::time_point m_End=Clock::time_point::max();
	int m_Follow=300;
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
	int m_LastThreat=-1,m_RescueId=-1,m_SafeSince=-1;
	bool m_LastDanger=false;
	struct Detour
	{
		int target=-1,since=-1,last=-1,search=-1;
		vec2 origin{},goal{},corner{},avoidStep{};
		bool alternate=false,waiting=false,interrupted=false;
	};
	Detour m_Detour{};
	CAvoid m_Defense;
	// Remember a visible strip while a moving opponent escapes the
	// five-tile scoring neighborhood. Never retain a character pointer.
	struct Objective
	{
		int id=-1,seen=-1;
		vec2 goal{};
		bool resisting=false;
	};
	Objective m_Objective{};
	bool Allied(int id)const{return id>=0 && id<MAX_CLIENTS && m_Allies[id];}
	static bool RiskSoon(CGameWorld &world,CCharacter &p,int ticks,vec2 *impact=nullptr,bool fastSweep=false)
	{
		auto pos=p.GetPos(),vel=p.Core()->m_Vel;
		const float gravity=world.GetTuning(p.GetOverriddenTuneZone())->m_Gravity;
		// MoveBox here uses zero elasticity. Even with collisions, the
		// center cannot leave this rectangle. Include probe offsets and
		// rounding. Only skip the replay if the entire sweep is clear.
		if((fastSweep || ticks>=4) && ticks<=14)
		{
			auto *map=world.Collision();
			// Bound cumulative substep rounding as well as the 9-unit
			// probes. Large coordinates fall back to the exact replay.
			const float pad=10.f+std::max(std::abs(pos.x),std::abs(pos.y))*0.00015f;
			const vec2 bound(std::abs(vel.x)*ticks+pad,
				std::abs(vel.y)*ticks+std::abs(gravity)*(ticks*(ticks+1)/2)+pad);
			const vec2 lo=pos-bound,hi=pos+bound;
			if(lo.x>0.f && lo.y>0.f && hi.x<map->GetWidth()*32.f && hi.y<map->GetHeight()*32.f &&
				bound.x<96.f && bound.y<96.f)
			{
				bool clear=true;
				for(int y=int(lo.y/32);clear && y<=int(hi.y/32);++y)
				for(int x=int(lo.x/32);x<=int(hi.x/32);++x)
				{
					const int index=y*map->GetWidth()+x;
					if(HazardTile(map->GetTileIndex(index)) || HazardTile(map->GetFrontTileIndex(index)))
					{clear=false;break;}
				}
				if(clear)return false;
			}
		}
		for(int i=0;i<ticks;++i)
		{
			const auto before=pos;
			const auto previousVelocity=vel;
			vel.y+=gravity;
			if(length(vel)>80.f)vel=normalize(vel)*80.f;
			world.Collision()->MoveBox(&pos,&vel,CCharacterCore::PhysicalSizeVec2(),vec2(0,0));
			if(TileRisk(*world.Collision(),pos))
			{
				if(impact)*impact=pos;
				return true;
			}
			// A fixed point of this particular ballistic recurrence stays
			// fixed. This shortcut never applies to interactive world ticks.
			if(pos==before && vel==previousVelocity)return false;
		}
		return false;
	}
	// A hook button release is also the first step of a re-hook.
	// Retain the last confirmed caster through a short reset window.
	int m_PullTick=-1,m_Puller=-1,m_HardPull=-1;
	// One visibility pass ranks every collidable opponent. Keep only the
	// four most urgent inputs for additional replays on a crowded server.
	struct ThreatSet
	{
		int size=0;
		struct Entry {int id;float score;};
		Entry top[4];
		void Add(int id,float score)
		{
			int k=size;
			while(k && score>top[k-1].score)
			{
				if(k<4)top[k]=top[k-1];
				--k;
			}
			if(k<4)top[k]={id,score};
			size=std::min(4,size+1);
		}
	};
	void CounterGroup(CCharacter &actor,const ThreatSet &group,int tick)
	{
		for(int j=0;j<group.size;++j)
		{
			const auto &entry=group.top[j];
			auto *p=m_Sim.GetCharacterById(entry.id);
			if(!p || Frozen(*p))continue;
			auto in=p->AvoidInput();
			const auto d=actor.GetPos()-p->GetPos();
			const auto gap=length(d);
			const bool ready=g_Config.m_ClAvoidDummyCounter && p->AvoidHammerReady() && !p->HammerHitDisabled() && gap<63.f;
			// Re-evaluate the simulated hook after each release. The
			// initial attachment flag becomes stale during longer replies.
			const auto &model=m_Profiles[entry.id];
			const bool rhythmic=g_Config.m_ClAvoidDummyCombatPredict && g_Config.m_ClAvoidDummyLearning && model.hookPeriod>model.hookLength &&
				model.hookLength>0 && model.tick-model.hookStart<model.hookPeriod;
			const bool cast=!rhythmic || (model.tick-model.hookStart+tick+1)%model.hookPeriod<model.hookLength;
			const bool hook=cast && g_Config.m_ClAvoidDummyCombatPredict &&
				p->Core()->m_Tuning.m_PlayerHooking && !p->Core()->m_HookHitDisabled &&
				p->Core()->m_HookState==HOOK_IDLE && tick>=1 && gap<p->Core()->m_Tuning.m_HookLength;
			// Release on the observed cadence instead of making every
			// attacker hold the hook for the entire simulated trajectory.
			if(!cast && in.m_Hook){in.m_Hook=0;p->OnPredictedInput(&in);}
			if(!ready && !hook)continue;
			const auto aim=avoid_hammer::Toward(d.x,d.y);
			in.m_TargetX=aim.x;in.m_TargetY=aim.y;
			if(hook)in.m_Hook=1;
			in.m_Fire=dummy_ai::Fire(p->AvoidFire(),ready,INPUT_STATE_MASK);
			if(ready)p->OnDirectInput(&in);
			p->OnPredictedInput(&in);
		}
	}
	struct Pressure
	{
		int count=0,pulls=0,caster=-1,melee=-1,flank=-1;
		float drag=0.f;
		bool imminent=false,reset=false;
	};
	int Threat(CGameWorld &world,CCharacter &self,Pressure &field,bool rescue,ThreatSet *group)
	{
		const int now=world.GameTick();
		if(now<m_PullTick || now-m_PullTick>10 || m_CommandId!=self.GetCid())m_Puller=-1;
		int best=-1;
		float rank=1e30f,strongest=0.f,closest=1e30f;
		for(int i=0;i<MAX_CLIENTS;++i)
		{
			auto *p=world.GetCharacterById(i);
			if(!p || p==&self || Allied(i) || !self.CanCollide(i))continue;
			const auto *k=p->Core();
			if(Frozen(*p) && (!k->m_LiveFrozen || k->m_DeepFrozen || p->m_FreezeTime))continue;
			const auto delta=p->GetPos()-self.GetPos();
			const float d=length(delta);
			const bool attached=k->HookedPlayer()==self.GetCid();
			const auto &t=*world.GetTuning(p->GetOverriddenTuneZone());
			const float reach=t.m_HookLength;
			const bool flying=k->m_HookState==HOOK_FLYING;
			if(!attached && !flying && d>std::max(360.f,reach+32.f))continue;
			if(!attached && world.Collision()->IntersectLine(self.GetPos(),p->GetPos(),nullptr,nullptr))continue;
			++field.count;
			const auto ray=self.GetPos()-k->m_HookPos;
			const float along=dot(ray,k->m_HookDir);
			const float eta=along/std::max(1.f,float(t.m_HookFireSpeed));
			const bool incoming=flying && eta>=0.f && eta<=3.f &&
				length(ray+self.Core()->m_Vel*eta-k->m_HookDir*along)<38.f;
			if((attached || incoming) && reach>0.f && t.m_PlayerHooking && !k->m_HookHitDisabled)
			{
				++field.pulls;
				const float force=delta.x*1.5f*t.m_HookDragAccel/reach;
				field.drag+=force;
				if(rescue && !field.imminent && Vulnerability(world,self,*p).ticks)field.imminent=true;
				if(std::abs(force)>strongest){strongest=std::abs(force);field.caster=i;}
			}
			// A jump to dodge a hammer gives up ground friction. Check
			// whether an idle hook across the strip could exploit it.
			if(!rescue && d<reach && std::abs(delta.x)>88.f && k->m_HookState==HOOK_IDLE &&
				t.m_PlayerHooking && !k->m_HookHitDisabled && g_Config.m_ClAvoidDummyCombatPredict)
			{
				for(float x=24.f;x<std::min(152.f,std::abs(delta.x));x+=24.f)
					if(TileRisk(*world.Collision(),self.GetPos()+vec2(delta.x>0?x:-x,0)))
					{
						field.flank=i;
						break;
					}
			}
			const float contact=distance(p->GetPos()+k->m_Vel*2.f,self.GetPos()+self.Core()->m_Vel*2.f);
			if(p->AvoidHammerReady() && !p->HammerHitDisabled() && std::min(contact,d)<88.f &&
				std::min(contact,d)<closest)
			{
				closest=std::min(contact,d);
				field.melee=i;
			}
			if(group)
			{
				if(g_Config.m_ClAvoidDummyLearning)
				{
					auto &model=m_Profiles[i];
					if(now<model.tick || now-model.tick>150)m_Learned[i]={};
					model.Update(*p,now);
				}
				const float closing=std::clamp(d-contact,-40.f,40.f);
				const bool melee=p->AvoidHammerReady() && !p->HammerHitDisabled() && std::min(d,contact)<75.f;
				const bool exposed=(attached || incoming || melee) && Vulnerability(world,self,*p).ticks;
				// Stick with a viable combo until a more urgent lane opens.
				const float priority=(exposed?320.f:0.f)+(melee?240.f:0.f)+
					(attached?145.f:incoming?95.f:0.f)+(i==m_LastTarget?42.f:0.f)+
					(self.Core()->HookedPlayer()==i?48.f:0.f)+closing*1.5f-d;
				group->Add(i,priority);
			}
			const float r=d-(attached?500.f:0.f)-(p->GetActiveWeapon()==WEAPON_HAMMER?40.f:0.f);
			// Tracking a distant caster must not start a close-range duel.
			if((d<=360.f || attached || incoming) && r<rank){rank=r;best=i;}
		}
		if(field.caster>=0)
		{
			m_Puller=field.caster;
			m_PullTick=now;
		}
		else if(m_Puller>=0 && field.count>1)
		{
			auto *p=world.GetCharacterById(m_Puller);
			if(p && !Allied(m_Puller) && !Frozen(*p) && self.CanCollide(m_Puller) &&
				p->Core()->m_HookState==HOOK_IDLE && distance(p->GetPos(),self.GetPos())<p->Core()->m_Tuning.m_HookLength &&
				!world.Collision()->IntersectLineTeleHook(p->GetPos(),self.GetPos(),nullptr,nullptr))
			{
				field.reset=true;
				field.caster=m_Puller;
				field.drag=p->GetPos().x-self.GetPos().x;
			}
		}
		if(field.caster<0 && field.flank>=0 && field.melee>=0 && field.melee!=field.flank)
		{
			const float dx=world.GetCharacterById(field.flank)->GetPos().x-self.GetPos().x;
			if(dx*(world.GetCharacterById(field.melee)->GetPos().x-self.GetPos().x)<0.f)
			{
				field.reset=true;
				field.caster=field.flank;
				field.drag=dx;
			}
		}
		return best;
	}
	static bool Frozen(CCharacter &p)
	{
		const auto *k=p.Core();
		if(p.m_FreezeTime!=0 || k->m_DeepFrozen || k->m_LiveFrozen)return true;
		if(!k->m_IsInFreeze)return false;

		// Vanilla prediction marks switch-tile contact even while the team's
		// switch is off or its regular freeze delay is zero. Retain all
		// other contact handling, including mixed game/front and death tiles.
		auto *map=p.Collision();
		if(!map)return true;
		const auto pos=p.GetPos();
		const int at=map->GetPureMapIndex(pos);
		const int type=map->GetSwitchType(at);
		if(!FreezeTile(type) || HazardTile(map->GetTileIndex(at)) || HazardTile(map->GetFrontTileIndex(at)))return true;
		const float radius=p.GetProximityRadius()/3.f;
		for(float x:{-radius,radius})for(float y:{-radius,radius})
			if(map->GetCollisionAt(pos.x+x,pos.y+y)==TILE_DEATH || map->GetFrontCollisionAt(pos.x+x,pos.y+y)==TILE_DEATH)return true;

		const int team=p.Team();
		if(k->m_Invincible || team==p.TeamsCore()->TeamSuper() || (type==TILE_FREEZE && map->GetSwitchDelay(at)<=0))return false;
		const int number=map->GetSwitchNumber(at);
		if(number==0)return true;
		const auto &switches=p.Switchers();
		if(number<0 || number>=(int)switches.size() || team<0 || team>=NUM_DDRACE_TEAMS)return true;
		return switches[number].m_aStatus[team];
	}
	static bool FreezeTile(int t){return t==TILE_FREEZE || t==TILE_DFREEZE || t==TILE_LFREEZE;}
	static bool OnFreeze(CCollision &map,vec2 pos)
	{
		const int i=map.GetPureMapIndex(pos);
		return FreezeTile(map.GetTileIndex(i)) || FreezeTile(map.GetFrontTileIndex(i));
	}
	// Only project a controllable exit off the strip. DDNet clears the
	// freeze start on thaw, so a tee still on the tile freezes again.
	static vec2 AfterThaw(CCollision &map,CCharacter &p,int ticks)
	{
		auto pos=p.GetPos(),v=p.Core()->m_Vel;
		const auto &t=p.Core()->m_Tuning;
		const int thaw=std::max(1,p.m_FreezeTime-1);
		const auto input=p.AvoidInput();
		for(int i=0;i<ticks;++i)
		{
			const bool ground=map.IsOnGround(pos,CCharacterCore::PhysicalSize());
			v.y+=t.m_Gravity;
			if(i==thaw && ground && input.m_Jump)v.y=-t.m_GroundJumpImpulse;
			if(i>=thaw && input.m_Direction)
			{
				const float accel=ground?t.m_GroundControlAccel:t.m_AirControlAccel;
				const float limit=ground?t.m_GroundControlSpeed:t.m_AirControlSpeed;
				v.x=SaturatedAdd(-limit,limit,v.x,input.m_Direction*accel);
			}
			else v.x*=ground?t.m_GroundFriction:t.m_AirFriction;
			map.MoveBox(&pos,&v,CCharacterCore::PhysicalSizeVec2(),vec2(t.m_GroundElasticityX,t.m_GroundElasticityY));
			pos=vec2(round_to_int(pos.x),round_to_int(pos.y));
			if(OnFreeze(map,pos))break;
		}
		return pos;
	}
	static bool NeedsReturn(CCollision &map,CCharacter &p)
	{
		const auto *k=p.Core();
		if(!Frozen(p))return false;
		if(k->m_DeepFrozen)return false;
		auto pos=p.GetPos();
		if(!OnFreeze(map,pos))return true;
		if(!k->m_LiveFrozen && p.m_FreezeTime<=0)return true;
		// Watch a sliding target until it comes to rest inside the strip.
		auto vel=k->m_Vel;
		// Include the descent from a hammer launch. A stationary X is
		// insufficient when a gap in the floor lies below the strip.
		const int lookAhead=std::clamp(p.m_FreezeTime,8,64);
		for(int i=0;i<lookAhead;++i)
		{
			// Passive coast is only a risk hint. The 180-tick watch uses actual positions.
			const auto &t=k->m_Tuning;
			vel.y+=t.m_Gravity;
			vel.x*=map.IsOnGround(pos,CCharacterCore::PhysicalSize())?t.m_GroundFriction:t.m_AirFriction;
			// Match CCharacterCore::Move and Quantize. On a narrow strip
			// subpixel drift can change which bank supports the landing.
			const float ramp=VelocityRamp(length(vel)*50.f,t.m_VelrampStart,t.m_VelrampRange,t.m_VelrampCurvature);
			if(!(ramp>0.f))return true;
			vel.x*=ramp;
			map.MoveBox(&pos,&vel,CCharacterCore::PhysicalSizeVec2(),vec2(t.m_GroundElasticityX,t.m_GroundElasticityY));
			pos=vec2(round_to_int(pos.x),round_to_int(pos.y));
			vel=vec2(round_to_int(vel.x/ramp*256.f)/256.f,round_to_int(vel.y*256.f)/256.f);
			if(!OnFreeze(map,pos))return true;
			if(dot(vel,vel)<0.0001f && map.IsOnGround(pos,CCharacterCore::PhysicalSize()))break;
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
		std::array<unsigned char,121> cells;
	};
	using Terrain=std::array<Neighborhood,32>;
	Terrain m_Nearby{};
	Terrain *m_Shared=nullptr;
	dummy_ai::Orders m_Peers{};
	int m_PeerCount=0;
	// Only the first tick of a submitted movement is known. No speculative
	// direct input: never synthesize fire edges or weapon changes for allies.
	void ApplyPeers()
	{
		for(int j=0;j<m_PeerCount;++j)
		{
			const auto &p=m_Peers[j];
			auto *ally=m_Sim.GetCharacterById(p.id);
			if(!ally || Frozen(*ally))continue;
			auto in=ally->AvoidInput();
			in.m_Direction=p.dir;in.m_Jump=p.jump;in.m_Hook=p.hook;
			in.m_TargetX=p.x;in.m_TargetY=p.y;
			ally->OnPredictedInput(&in);
		}
	}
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
					area.cells[area.count++]=static_cast<unsigned char>((y-cy+5)*11+x-cx+5);
			}
		}
		float best=192.f*192.f;
		for(int i=0;i<area.count;++i)
		{
			const int offset=area.cells[i];
			const vec2 center((cx+offset%11-5)*32+16,(cy+offset/11-5)*32+16);
			const vec2 d=center-p;
			const float squared=dot(d,d);
			if(squared<best)
			{
				best=squared;
				if(nearest)*nearest=center;
			}
		}
		return std::sqrt(best);
	}
	float FreezeDistance(CCollision &map,vec2 p,vec2 *nearest=nullptr)
	{
		const unsigned key=unsigned(int(p.x/32))+11u*unsigned(int(p.y/32));
		return DistanceToFreeze(map,p,nearest,(m_Shared?*m_Shared:m_Nearby)[key%m_Nearby.size()]);
	}
	// Only collidable tees obstruct a rescue. Sweep their next two ticks
	// against the lane, including players entering from the side.
	struct Lane
	{
		std::array<vec2,MAX_CLIENTS> pos,step;
		int count=0;
		Lane(CGameWorld &world,CCharacter &self,CCharacter &target)
		{
			for(int i=0;i<MAX_CLIENTS;++i)
			{
				auto *p=world.GetCharacterById(i);
				if(!p || p==&self || p==&target || !self.CanCollide(i))continue;
				pos[count]=p->GetPos();
				step[count++]=p->Core()->m_Vel;
			}
		}
		bool Blocked(vec2 from,vec2 to,float radius=30.f)const
		{
			const auto d=to-from;
			const float scale=1.f/std::max(1.f,dot(d,d));
			for(int i=0;i<count;++i)
				for(int j=0;j<=2;++j)
				{
					const auto rel=pos[i]+step[i]*float(j)-from;
					if(length(rel-d*std::clamp(dot(rel,d)*scale,0.f,1.f))<radius)return true;
				}
			return false;
		}
	};
	// Search for a clear hammer position. Unlike a closest-cell heuristic,
	// this can lead away from the ally to reach a gap in a platform.
	static vec2 RescueCorner(CCollision &map,vec2 start,vec2 goal,vec2 avoidStep,Clock::time_point end,const Lane &lane,float reach,bool &interrupted)
	{
		constexpr int N=41,mid=N*N/2;
		const int ox=int(start.x/32)-N/2,oy=int(start.y/32)-N/2;
		auto center=[&](int i){return vec2((ox+i%N)*32+16,(oy+i/N)*32+16);};
		std::array<int,N*N> parent{},queue{};
		// Do not walk into a frozen pit looking for a hammer cell.
		// Prefer a firing position above the victim with a clear extraction ray.
		const bool extract=OnFreeze(map,goal);
		int head=0,tail=1;
		queue[0]=mid;
		parent[mid]=mid+1;
		while(head<tail)
		{
			if((head&31)==0 && Clock::now()>=end){interrupted=true;return start;}
			int i=queue[head++];
			const auto at=center(i);
			const float gap=distance(at,goal);
			const bool hook=extract && gap<reach-32.f && at.y<=goal.y-16.f;
			if(i!=mid && (gap<60.f || hook) && !lane.Blocked(at,goal) &&
				!map.IntersectLine(at,goal,nullptr,nullptr) &&
				(!hook || !map.IntersectLineTeleHook(at,goal,nullptr,nullptr)))
			{
				// Stop at the first corner. Cutting it diagonally can hit the wall.
				int corner=i;
				while(parent[i]!=mid+1)
				{
					const int p=parent[i]-1;
					if(i-p!=p-(parent[p]-1))corner=p;
					i=p;
				}
				return center(corner);
			}
			const int side=avoidStep.x>0?-1:1;
			for(int step:{side,-side,-N,N})
			{
				const int j=i+step;
				if(j<0 || j>=N*N || parent[j] || std::abs(j%N-i%N)>1)continue;
				// Temporarily exclude the first step of a failed path. If it
				// was the only exit, wait before retrying instead of spamming it.
				if(i==mid && dot(center(j)-center(mid),avoidStep)>0.f)continue;
				parent[j]=i+1;
				const int x=ox+j%N,y=oy+j/N;
				if(x<0 || y<0 || x>=map.GetWidth() || y>=map.GetHeight())continue;
				const auto point=center(j);
				if(!map.TestBox(point,CCharacterCore::PhysicalSizeVec2()) && !TileRisk(map,point) && !lane.Blocked(center(i),point,27.f))
					queue[tail++]=j;
			}
		}
		return start;
	}
	static vec2 Navigation(CCollision &map,vec2 start,vec2 goal)
	{
		constexpr int N=21,C=N/2;
		const int sx=(int)(start.x/32),sy=(int)(start.y/32);
		// Query only reachable cells. No persistent cache of switches or entities.
		auto passable=[&](int i){
			const int mx=sx+i%N-C,my=sy+i/N-C;
			if(mx<0||my<0||mx>=map.GetWidth()||my>=map.GetHeight())return false;
			const vec2 at(mx*32.f+16.f,my*32.f+16.f);
			return !map.TestBox(at,CCharacterCore::PhysicalSizeVec2()) && !TileRisk(map,at);
		};
		const int gx=std::clamp((int)(goal.x/32)-sx+C,-N,2*N);
		const int gy=std::clamp((int)(goal.y/32)-sy+C,-N,2*N);
		const int cell=dummy_ai::FindWaypoint<N>(passable,C*N+C,gx,gy);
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
	static bool HammerPressure(CGameWorld &world,CCharacter &p)
	{
		const int age=world.GameTick()-p.GetAttackTick();
		return g_Config.m_ClAvoidDummyCounter && p.GetActiveWeapon()==WEAPON_HAMMER && age>=0 && age<40;
	}
	// Estimate time to a hazardous landing under an external impulse.
	// This only proposes moves. Validate them in a detached world before
	// overriding pursuit, including the opponent's next attack.
	struct Exposure
	{
		int ticks=0,away=0;
		bool pull=false,ceiling=false;
	};
	static Exposure Vulnerability(CGameWorld &world,CCharacter &self,CCharacter &enemy)
	{
		auto pos=self.GetPos(),v=self.Core()->m_Vel;
		const vec2 d=enemy.GetPos()-pos;
		const float gap=length(d);
		if(gap<1.f)return {};
		const auto *k=enemy.Core();
		const auto &t=*world.GetTuning(enemy.GetOverriddenTuneZone());
		const auto &local=*world.GetTuning(self.GetOverriddenTuneZone());
		const float reach=t.m_HookLength;
		const float closing=dot(v-k->m_Vel,d)/gap;
		const bool attached=k->HookedPlayer()==self.GetCid();
		const auto tip=pos-k->m_HookPos;
		const float along=dot(tip,k->m_HookDir);
		const bool incoming=k->m_HookState==HOOK_FLYING && along>0 && along<t.m_HookFireSpeed*2.f &&
			length(tip-k->m_HookDir*along)<self.GetProximityRadius()+2.f;
		const bool pull=(attached || incoming) && reach>0.f && t.m_PlayerHooking && !k->m_HookHitDisabled;
		// The safety margin grows with closing speed and remaining stopping distance.
		const float accel=std::max(0.1f,float(self.IsGrounded()?local.m_GroundControlAccel:local.m_AirControlAccel));
		const float speed=std::max(0.f,closing);
		const float margin=63.f+std::min(96.f,speed*2.f+speed*speed/(2.f*accel));
		const bool hit=enemy.AvoidHammerReady() && !enemy.HammerHitDisabled() && gap<=margin &&
			(closing>1.f || enemy.AvoidInput().m_Direction || HammerPressure(world,enemy));
		if(!hit && !pull)return {};
		const int eta=hit?std::clamp(int((gap-60.f)/std::max(1.f,speed)),0,5):100;
		const vec2 dir=d/gap;
		const vec2 start=pos;
		for(int i=0;i<10;++i)
		{
			if(i==eta)v+=(vec2(0,-1)+normalize(-dir+vec2(0,-1.1f))*10.f)*float(t.m_HammerStrength);
			if(pull && (attached || i>0))
			{
				const vec2 drag=(enemy.GetPos()-pos)*(1.5f*t.m_HookDragAccel/reach);
				const float limit=t.m_HookDragSpeed;
				v.x=SaturatedAdd(-limit,limit,v.x,drag.x);
				v.y=SaturatedAdd(-limit,limit,v.y,drag.y);
			}
			v.y+=local.m_Gravity;
			world.Collision()->MoveBox(&pos,&v,CCharacterCore::PhysicalSizeVec2(),vec2(0,0));
			if(TileRisk(*world.Collision(),pos))
				return {i+1,pos.x>start.x?-1:1,pull,pos.y<start.y-20.f};
		}
		return {};
	}
	void React(CCharacter &target,CCharacter &self,Reaction reaction,int tick)
	{
		if(reaction==Observed || (Frozen(target) && (!target.Core()->m_LiveFrozen || target.m_FreezeTime || target.Core()->m_DeepFrozen)))return;
		auto in=target.AvoidInput();
		in.m_PlayerFlags=PLAYERFLAG_PLAYING;
		const auto delta=self.GetPos()-target.GetPos();
		const int toward=delta.x>=0?1:-1;
		const bool challenge=reaction==Counter || reaction==GroundReply;
		in.m_Direction=challenge?toward:-toward;
		// Keep lateral motion independent of jumps and terrain hooks.
		if(reaction==DoubleJump || reaction==Anchor)
			in.m_Direction=target.AvoidInput().m_Direction;
		if(reaction==RunLeft)in.m_Direction=-1;
		if(reaction==RunRight)in.m_Direction=1;
		if(reaction==Resist)in.m_Direction=target.Core()->m_Vel.x>0?-1:1;
		in.m_Jump=(reaction==DoubleJump && (tick==1 || tick==6)) ||
			((reaction==Evade || reaction==Counter) && tick==0);
		in.m_Hook=challenge && length(delta)<380.f;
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
		if(reaction==Forecast)
		{
			const auto &model=m_Profiles[target.GetCid()];
			in=target.AvoidInput();
			const int ahead=tick+1;
			const int sinceJump=model.tick-model.lastJump;
			in.m_Jump=model.period && sinceJump<model.period && (sinceJump+ahead)%model.period==0;
			const int sinceHook=model.tick-model.hookStart;
			if(model.hookPeriod && sinceHook<model.hookPeriod)
				in.m_Hook=(sinceHook+ahead)%model.hookPeriod<model.hookLength;
			in.m_Direction=model.heading;
			if(model.turnPeriod>=4 && model.run<=model.turnPeriod &&
				((model.run+tick)/model.turnPeriod)%2)in.m_Direction=-model.heading;
		}
		if(challenge)
		{
			if(reaction==Counter && HammerPressure(m_Sim,target))
			{
				in.m_Jump=target.AvoidInput().m_Jump;
				in.m_Hook=target.AvoidInput().m_Hook;
			}
			const auto aim=avoid_hammer::Toward(delta.x,delta.y);
			in.m_TargetX=aim.x;in.m_TargetY=aim.y;
			const bool strike=target.AvoidHammerReady() && length(delta)<63.f;
			in.m_Fire=dummy_ai::Fire(target.AvoidFire(),strike,INPUT_STATE_MASK);
			target.OnDirectInput(&in);
		}
		target.OnPredictedInput(&in);
	}
	// Only the real outgoing command can authorize an intentional thaw.
	// Keep nested trials conservative and never overwrite their world.
	bool ImmediateReturn(CGameWorld &world,CCharacter &self,CCharacter &target,CNetObj_PlayerInput in)
	{
		auto &map=*world.Collision();
		if(&world==&m_Sim || target.m_FreezeTime<=0 || target.Core()->m_DeepFrozen ||
			target.Core()->m_LiveFrozen || OnFreeze(map,target.GetPos()) ||
			world.m_AvoidAmbiguous || world.m_AvoidTeleport || !world.m_WorldConfig.m_PredictWeapons ||
			!world.m_WorldConfig.m_PredictTiles || !world.m_WorldConfig.m_PredictFreeze ||
			self.GetActiveWeapon()!=WEAPON_HAMMER || Clock::now()>=m_End)return false;
		const int id=self.GetCid(),other=target.GetCid();
		for(int j=0;j<MAX_CLIENTS;++j)
		{
			auto *p=world.GetCharacterById(j);
			if(p && j!=id && j!=other && target.CanCollide(j) &&
				(p->Core()->HookedPlayer()==other || distance(p->GetPos(),target.GetPos())<100.f))return false;
		}
		// If another input could carry the tee across the edge on the
		// thaw tick, hold fire. A timeout is never a successful forecast.
		if(target.Core()->m_HookState!=HOOK_IDLE || target.AvoidInput().m_Hook)return false;
		for(int jump:{0,1})
		for(int dir:{0,-1,1})
		{
			m_Sim.CopyWorldAvoid(&world);
			m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=id;
			m_Sim.m_AvoidStrikeTarget=other;
			m_Sim.m_WorldConfig.m_PredictEvents=false;
			auto *a=m_Sim.GetCharacterById(id),*b=m_Sim.GetCharacterById(other);
			if(!a || !b)return false;
			a->OnDirectInput(&in);
			if(!m_Sim.m_AvoidStrikeConnected || b->m_FreezeTime)return false;
			auto reaction=b->AvoidInput();
			reaction.m_Direction=dir;
			reaction.m_Jump=jump;
			reaction.m_Hook=0;
			b->OnPredictedInput(&reaction);
			++m_Sim.m_GameTick;
			a->OnPredictedInput(&in);
			m_Sim.Tick();
			a=m_Sim.GetCharacterById(id);
			b=m_Sim.GetCharacterById(other);
			if(!a || !b || Frozen(*a) || b->m_FreezeTime<=0 || !OnFreeze(map,b->GetPos()) ||
				m_Sim.m_AvoidAmbiguous || m_Sim.m_AvoidTeleport || b->GameLayerClipped(b->GetPos()))return false;
			// Reject edge contacts that a different movement input could miss.
			const float margin=2.f+std::max(float(b->Core()->m_Tuning.m_GroundControlAccel),float(b->Core()->m_Tuning.m_AirControlAccel));
			for(int side:{-1,1})
				for(int up:{-1,1})
					if(!OnFreeze(map,b->GetPos()+vec2(side*margin,up*margin)))return false;
			if(NeedsReturn(map,*b) || Clock::now()>=m_End)return false;
		}
		return true;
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
			if(!p || p==&self || p==&target || !self.CanCollide(i))continue;
			const auto d=p->GetPos()-origin;
			if(length(d)>radius*1.25f+p->GetProximityRadius()+1.f)continue;
			if((guardian || i==ownerId || Allied(i) || Frozen(*p)) &&
				avoid_hammer::Protected(avoid_hammer::Center(wire,radius),d.x,d.y,radius*.5f+p->GetProximityRadius()))return false;
		}
		return true;
	}
	// Rotate only a free hammer aim. The final wire direction is tested
	// against every bystander with the same hit circle as a direct swing.
	bool RescueAim(CGameWorld &world,CCharacter &self,CCharacter &target,vec2 &aim,int ownerId)
	{
		const auto d=target.GetPos()-self.GetPos();
		if(length(d)>64.f || !self.AvoidHammerReady() || !self.CanCollide(target.GetCid()) ||
			world.Collision()->IntersectLine(self.GetPos(),target.GetPos(),nullptr,nullptr))return false;
		for(vec2 rot:{vec2(1,0),vec2(.966f,.259f),vec2(.866f,.5f),vec2(.707f,.707f),
			vec2(.5f,.866f),vec2(.259f,.966f),vec2(0,1)})
		{
			for(int sign:{1,-1})
			{
				const vec2 ray=d*rot.x+vec2(-d.y,d.x)*(rot.y*sign);
				if(CanSwing(world,self,target,ray,true,ownerId)){aim=ray;return true;}
				if(!rot.y)break;
			}
		}
		return false;
	}
	bool SafeHook(CGameWorld &world,CCharacter &self,CCharacter *target,const Action &a,bool guardian,bool rescue)const
	{
		if(!a.hook)return true;
		const auto *k=self.Core();
		const int held=k->HookedPlayer(),targetId=target?target->GetCid():-1;
		auto forbidden=[&](int i){return (guardian && (!rescue || i!=targetId)) ||
			dummy_ai::ProtectedHook(i,targetId,rescue,Allied(i));};
		if(held>=0)return !forbidden(held);
		const bool flying=k->m_HookState==HOOK_FLYING;
		if(!flying && k->m_HookState!=HOOK_IDLE)return true;
		const auto origin=flying?k->m_HookPos:self.GetPos();
		const float reach=std::clamp((float)world.GetTuning(self.GetOverriddenTuneZone())->m_HookLength,0.f,1600.f);
		const auto wire=avoid_hammer::Toward(a.aim.x,a.aim.y);
		const auto dir=flying?k->m_HookDir:normalize(vec2(wire.x,wire.y));
		// Check the actual tip on every flight tick, even if the target dodges.
		// The initial segment also includes the tee's launch offset.
		const float step=std::max(1.f,(float)k->m_Tuning.m_HookFireSpeed)+(flying?0.f:42.f);
		float scan=reach;
		if(target && !guardian && !Allied(targetId))
		{
			const auto offset=target->GetPos()-origin;
			const float along=dot(offset,dir);
			if(along>0.f && length(offset-dir*along)<26.f)
				scan=std::min(reach,std::max(step+16.f,along+36.f));
		}
		float limit=scan;
		bool clipped=false;
		for(int i=0;i<MAX_CLIENTS;++i)
		{
			auto *p=world.GetCharacterById(i);
			if(!p || p==&self || !forbidden(i) || !self.CanCollide(i))continue;
			const auto d=p->GetPos()-origin;
			const auto next=d+p->Core()->m_Vel;
			const float along=dot(d,dir),projected=dot(next,dir);
			const bool current=along>=(flying?-32.f:0.f) && along<=limit+32.f && length(d-dir*along)<36.f;
			const bool future=projected>=0.f && projected<=limit+32.f && length(next-dir*projected)<36.f;
			if(!current && !future)continue;
			// The map trace is needed only if a protected tee intersects the ray.
			if(!clipped)
			{
				vec2 end=origin+dir*scan;
				world.Collision()->IntersectLineTeleHook(origin,end,&end,nullptr);
				limit=distance(origin,end);
				clipped=true;
			}
			if((current && along<=limit+32.f) || (future && projected<=limit+32.f))return false;
		}
		return true;
	}
	CNetObj_PlayerInput Input(CGameWorld &world,CCharacter &self,CCharacter *target,
		Action a,int fire,bool guardian,int ownerId,bool rescue=false)
	{
		// A terrain hook may be the only escape even with no enemy in range.
		if(!target)a.swing=false;
		if(!guardian && target && Allied(target->GetCid())){a.swing=false;a.hook=0;}
		if(target && !guardian && a.hook && self.Core()->HookedPlayer()==target->GetCid())
		{
			const auto pos=target->GetPos();
			const auto vel=target->Core()->m_Vel;
			if(Frozen(*target) && !NeedsReturn(*world.Collision(),*target))a.hook=0;
			// A pull towards us also needs a release before it crosses the strip.
			if(!a.brakePull && g_Config.m_ClAvoidDummyFreezeIntel && !OnFreeze(*world.Collision(),pos) &&
				(OnFreeze(*world.Collision(),pos+vel) || OnFreeze(*world.Collision(),pos+vel*2.f)))
				a.hook=0;
		}
		if(!a.brakePull && target && !guardian && a.hook && g_Config.m_ClAvoidDummyFreezeIntel &&
			dot(target->Core()->m_Vel,target->GetPos()-self.GetPos())>0.f &&
			FreezeDistance(*world.Collision(),target->GetPos()+target->Core()->m_Vel*2.f)+3.f<FreezeDistance(*world.Collision(),target->GetPos()))
			a.hook=0;
		if(!SafeHook(world,self,target,a,guardian,rescue))
		{
			a.hook=0;
			// A teammate behind the target can occlude the center ray.
			// Look for a tangent within the target's actual hook radius,
			// retaining the full protection test for every alternative.
			if(!guardian && target && !a.swing && a.brakePull &&
				self.Core()->m_HookState==HOOK_IDLE && a.aim==target->GetPos()-self.GetPos() && length(a.aim)>70.f)
			{
				const vec2 ray=a.aim,normal=normalize(vec2(-ray.y,ray.x));
				for(float offset:{18.f,-18.f,24.f,-24.f,28.f,-28.f})
				{
					a.aim=ray+normal*offset;
					a.hook=1;
					if(SafeHook(world,self,target,a,guardian,rescue))break;
					a.hook=0;
				}
			}
		}
		if(guardian && !rescue)a.swing=false;
		// Swings in the opposite direction only help the escaping runner.
		// Preserve a defensive strike against a hook attached to us.
		if(!guardian && target && a.swing && m_Objective.id==target->GetCid() && m_Objective.resisting &&
			(target->GetPos().x-self.GetPos().x)*(m_Objective.goal.x-target->GetPos().x)<=0.f &&
			target->Core()->HookedPlayer()!=self.GetCid())
			a.swing=false;
		if(target && a.swing && (!a.hook || self.Core()->HookedPlayer()==target->GetCid()))
		{
			a.aim=target->GetPos()-self.GetPos();
			if(guardian)a.swing=RescueAim(world,self,*target,a.aim,ownerId);
		}
		CNetObj_PlayerInput in{};
		in.m_PlayerFlags=PLAYERFLAG_PLAYING;
		in.m_Direction=a.dir;in.m_Jump=a.jump;in.m_Hook=a.hook;
		in.m_WantedWeapon=WEAPON_HAMMER+1;
		in.m_NextWeapon=m_NextWeapon;
		in.m_PrevWeapon=m_PrevWeapon;
		const auto aim=avoid_hammer::Toward(a.aim.x,a.aim.y);
		in.m_TargetX=aim.x;in.m_TargetY=aim.y;
		bool swing=false;
		if(a.swing && target && !Frozen(self) && CanSwing(world,self,*target,a.aim,guardian,ownerId))
		{
			if(guardian)swing=rescue && Frozen(*target);
			else swing=!Allied(target->GetCid());
		}
		in.m_Fire=world.GameTick()==m_LastFireTick?fire:dummy_ai::Fire(fire,swing,INPUT_STATE_MASK);
		// Only the final outgoing packet may authorize a timer hit.
		if(swing && !guardian && &world==&m_Sim && Frozen(*target))
			in.m_Fire=dummy_ai::Fire(fire,false,INPUT_STATE_MASK);
		return in;
	}
	Evaluation Trial(CGameWorld &source,int selfId,int targetId,int ownerId,int mode,bool rescue,
		const Action &action,int horizon,float follow,int fire,Clock::time_point deadline,
		const CombatPlan *plan=nullptr,Reaction reaction=Observed,vec2 waypoint=vec2(0,0),bool navigation=false,int threatId=-1,bool settleOnly=false,bool exitOnly=false)
	{
		if(Clock::now()>=deadline)return {};
		m_Sim.CopyWorldAvoid(&source);
		m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=selfId;
		m_Sim.m_AvoidStrikeTarget=targetId;
		auto &cfg=m_Sim.m_WorldConfig;
		cfg.m_PredictEvents=false;
		cfg.m_PredictTiles=cfg.m_PredictDDRace=cfg.m_PredictWeapons=true;
		cfg.m_PredictFreeze=1;
		auto *self=m_Sim.GetCharacterById(selfId);
		auto *target=m_Sim.GetCharacterById(targetId);
		if(!self)return {};
		if(m_PeerCount)ApplyPeers();
		const bool guardian=mode==dummy_ai::Guardian;
		const vec2 start=self->GetPos();
		const bool combat=plan && !guardian;
		const bool freezeIntel=combat && !exitOnly && !settleOnly && g_Config.m_ClAvoidDummyFreezeIntel;
		const float aggression=combat?g_Config.m_ClAvoidDummyAggression*0.01f:1.f;
		const float initialHazard=freezeIntel&&target?FreezeDistance(*m_Sim.Collision(),target->GetPos()):0.f;
		const bool initialFrozen=target&&Frozen(*target);
		const float startGap=target?distance(start,target->GetPos()):0.f;
		float reward=0.f,safetyCost=0.f;
		float closestHazard=initialHazard;
		int safeRescueTicks=0,insideTicks=0;
		bool hooked=false,alwaysFrozen=combat && initialFrozen;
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
			if(m_Sim.m_AvoidTeleport || m_Sim.m_AvoidAmbiguous)return {-1e9f,true};
			const int held=self->Core()->HookedPlayer();
			if(held>=0 && ((guardian && (!rescue || held!=targetId)) ||
				dummy_ai::ProtectedHook(held,targetId,rescue,Allied(held))))
				return {-1e9f,true};
			hooked|=held>=0 && held==targetId;
			if(Frozen(*self)||self->GameLayerClipped(self->GetPos())||(!exitOnly && TileRisk(*m_Sim.Collision(),self->GetPos())))
				return {-20000.f+tick*100.f,true};
			if(exitOnly)
			{
				if(m_Sim.m_AvoidTeleport || OnFreeze(*m_Sim.Collision(),self->GetPos()))return {-20000.f,true};
				continue;
			}
			if(settleOnly)
			{
				if(!target || (initialFrozen && !Frozen(*target)))return {-20000.f,true};
				continue;
			}
			if(g_Config.m_ClAvoidDummySelfDefense && (tick%4==0 || tick+1==horizon))
			{
				safetyCost+=std::max(0.f,80.f-FreezeDistance(*m_Sim.Collision(),self->GetPos()))*0.45f;
				if(RiskSoon(m_Sim,*self,3,nullptr,combat))safetyCost+=180.f;
			}
			if(freezeIntel && target && tick%3==2)
			{
				const float remaining=FreezeDistance(*m_Sim.Collision(),target->GetPos());
				pushProgress+=std::clamp(initialHazard-remaining,-64.f,64.f);
				closestHazard=std::min(closestHazard,remaining);
			}
			if(target && combat)
			{
				const bool frozen=Frozen(*target);
				alwaysFrozen&=frozen;
				if(frozen && OnFreeze(*m_Sim.Collision(),target->GetPos()))++insideTicks;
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
		if(exitOnly)return {RiskSoon(m_Sim,*self,6)?-20000.f:0.f,true};
		if(settleOnly)
			return {0.f,true,target && Frozen(*target) && OnFreeze(*m_Sim.Collision(),target->GetPos()) &&
				!NeedsReturn(*m_Sim.Collision(),*target) && !RiskSoon(m_Sim,*self,6)};
		if(combat && target)
		{
			if(insideTicks>0 && !NeedsReturn(*m_Sim.Collision(),*target))
			{
				reward=1800.f+std::min(insideTicks,12)*120.f;
				if(insideTicks>=5)reward+=2600.f;
				reward-=length(target->Core()->m_Vel)*22.f;
			}
			else if(Frozen(*target))reward=0.f;
			else if(initialFrozen && target->m_FreezeTime==0)reward=-120.f;
		}
		float score=reward-safetyCost;
		const auto pos=self->GetPos();
		if(target)
		{
			const auto dest=target->GetPos();
			if(combat && m_Objective.resisting && m_Objective.id==targetId)
			{
				const float side=m_Objective.goal.x>dest.x?1.f:-1.f;
				const float offset=side*(pos.x-dest.x);
				const float progress=side*(dest.x-source.GetCharacterById(targetId)->GetPos().x);
				score+=std::clamp(progress,-60.f,60.f)*6.f;
				if(g_Config.m_ClAvoidDummyLearning && m_Profiles[targetId].Persistent() && !insideTicks)
				{
					score-=std::min(100.f,std::abs(pos.y-dest.y))*2.f;
					score+=side*target->Core()->m_Vel.x*12.f;
					if(offset>0.f && !hooked)score-=150.f;
				}
				if(hooked && offset>32.f)score+=std::min(80.f,offset)*1.5f;
			}
			const float dist=distance(pos,dest);
			if(guardian && !rescue)
				score-=std::abs(dist-follow)*2.f+length(self->Core()->m_Vel)*2.f;
			else if(guardian)
			{
				score+=FreezeDistance(*m_Sim.Collision(),dest)*5.f-dist*0.7f+(hooked?40.f:0.f);
				const bool atRisk=RiskSoon(m_Sim,*target,5);
				if(safeRescueTicks>=3 && !atRisk)score+=initialFrozen?4000.f:1000.f;
				if(!Frozen(*target) && atRisk)score-=500.f;
			}
			else if(combat)
			{
				score-=dist*(0.6f+aggression*0.7f);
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
				const bool struck=m_Sim.m_AvoidStrikeConnected;
				auto *opponent=source.GetCharacterById(targetId);
				if(opponent && HammerPressure(source,*opponent))
				{
					// Preserve a lateral striking lane instead of stacking vertically.
					if(!insideTicks && opponent->AvoidInput().m_Hook)
					{
						const float spread=std::abs(dest.x-pos.x);
						score-=std::abs(spread-46.f)*3.f;
						score-=std::min(160.f,std::abs(dest.y-pos.y))*1.5f;
					}
					if(!insideTicks && !opponent->AvoidInput().m_Hook)
						score-=std::min(160.f,std::abs(dest.y-pos.y))*4.f;
					if(m_Sim.m_AvoidHammerHit)score-=300.f;
					if(struck && (!freezeIntel || pushProgress>0.f || insideTicks))score+=320.f;
				}
				if(struck)
				{
					// Contact alone does not justify another hammer cycle.
					const bool fruitless=freezeIntel && initialHazard<192.f && !insideTicks &&
						closestHazard>=initialHazard-2.f && pushProgress<=0.f;
					score+=(fruitless?-64.f:35.f)*aggression;
				}
				if(hooked && (!freezeIntel || initialHazard>closestHazard))score+=30.f;
				if(!hooked && !struck && !insideTicks && !navigation && dist>60.f &&
					dist>=startGap-3.f)
					score-=65.f*aggression;
				// Favor controllable positions, especially when aggression is low.
				score-=std::max(0.f,64.f-FreezeDistance(*m_Sim.Collision(),pos))*(1.4f-aggression*0.7f);
			}
			else
				score-=FreezeDistance(*m_Sim.Collision(),dest)*4.f+dist*0.8f-(hooked?35.f:0.f);
		}
		else score-=distance(pos,start)*2.f+length(self->Core()->m_Vel);
		if(guardian && navigation)score+=(distance(start,waypoint)-distance(pos,waypoint))*(rescue?1.2f:3.f);
		score-=action.jump*2.f+action.hook*1.f+action.swing*2.f;
		return {score,true,false,alwaysFrozen && target};
	}
	// Look for a supported strip between us and a resisting target. A
	// grounded counter-pull needs tension before it can beat ground control.
	// Keep the line through the approach, then test actual release packets.
	bool Reel(CGameWorld &world,CCharacter &self,CCharacter &target,int owner,int fire,
		Clock::time_point end,Action &move)
	{
		const auto p=self.GetPos(),q=target.GetPos(),delta=q-p;
		const int side=delta.x>0?1:-1;
		const auto *k=self.Core();
		const auto &t=k->m_Tuning;
		const float span=std::abs(delta.x);
		const bool attached=k->HookedPlayer()==target.GetCid();
		if(!self.IsGrounded() || span<95.f || std::abs(delta.y)>(attached?320.f:150.f) ||
			m_Inputs.PursuitDelay() || m_Inputs.Settling(world.GameTick()) ||
			(!attached && (k->m_HookState!=HOOK_IDLE && k->m_HookState!=HOOK_FLYING)) ||
			(!attached && length(delta)>t.m_HookLength-18.f) || !t.m_PlayerHooking || k->m_HookHitDisabled ||
			target.Core()->HookedPlayer()==self.GetCid() || target.AvoidInput().m_Direction==-side)return false;
		auto &map=*world.Collision();
		if(map.IntersectLine(p,q,nullptr,nullptr))return false;
		float goal=0.f;
		for(int j=1;j<=10;++j)
		{
			const int x=int(p.x/32)+side*j;
			if(x<0 || x>=map.GetWidth())return false;
			const vec2 point(x*32+16,p.y);
			if(side*(point.x-q.x)>0.f || map.CheckPoint(point))break;
			if(OnFreeze(map,point))
			{
				if(!map.CheckPoint(point+vec2(0,22)))return false;
				goal=point.x;
				break;
			}
		}
		const float margin=side*(goal-p.x),rem=side*(q.x-goal);
		if(goal<=0.f || margin<62.f || rem<0.f)return false;
		const float closing=-side*target.Core()->m_Vel.x;
		const bool air=!target.IsGrounded() || target.AvoidInput().m_Hook;
		const float want=t.m_HookLength*(air?.84f:.75f);
		const float drift=side*k->m_Vel.x;
		const int dir=span<want-2.f+2.f*drift?-side:0;
		const Action reel{dir,0,1,false,delta,true},release{0,0,0,false,delta,true};
		auto test=[&](int duration,int depth){
			const CombatPlan plan{duration?reel:release,release,duration?duration:1,1};
			return Trial(world,self.GetCid(),target.GetCid(),owner,dummy_ai::Aggressive,false,
				plan.first,depth,m_Follow,fire,end,&plan,Observed,{},false,-1,true);
		};
		if(closing>0.f && rem<closing*10.f+35.f)
		{
			for(int n:{0,1,3,5,7,9,12})
			{
				const auto r=test(n,air?30:18);
				if(!r.complete)return false;
				if(r.settled)
				{
					auto *peer=m_Sim.GetCharacterById(target.GetCid());
					if(!peer || peer->GameLayerClipped(peer->GetPos()))return false;
					move=n?reel:release;
					return true;
				}
			}
		}
		// Yield to the existing brake and drop search near overshoot.
		const float decel=std::max(.1f,float(target.Core()->m_Tuning.m_GroundControlAccel));
		if(closing>0.f && rem<closing*closing/(2.f*decel)+10.f)return false;
		if(air && closing>0.f && rem<closing*10.f+16.f)return false;
		const auto r=test(10,10);
		if(!r.complete || r.score<=-10000.f)return false;
		auto *a=m_Sim.GetCharacterById(self.GetCid()),*b=m_Sim.GetCharacterById(target.GetCid());
		if(!a || !b || b->GameLayerClipped(b->GetPos()) || RiskSoon(m_Sim,*a,5) ||
			(!r.settled && a->Core()->HookedPlayer()!=target.GetCid()))return false;
		move=reel;
		return true;
	}
	// Take the inside of a chase instead of striking into a held movement
	// key on every reload. First cross vertically, then build tension. The
	// hook acceleration is proportional to separation, even in the air.
	struct Intercept
	{
		int id=-1,side=0,start=-1,last=-1;
		float edge=0.f;
		bool evade=false,low=false,anchor=false;
		float ground=0.f,draw=0.f;
		bool boost=false,planned=false,queued=false;
		int retry=-1;
		float reserve=4.f;
		bool bait=false,tug=true;
		float takeoff=120.f;
	};
	Intercept m_Intercept{};
	// The close braking line assumes last tick's command reached the
	// predicted world. Don't depend on it after an unacknowledged edge.
	int m_CommandTick=-1,m_CommandId=-1,m_RecoveryUntil=-1;
	CNetObj_PlayerInput m_Command{};
	dummy_ai::InputHistory<CNetObj_PlayerInput> m_Inputs;
	void ObserveControl(CCharacter &self,int tick)
	{
		if(m_CommandTick<0 || tick<m_CommandTick || tick-m_CommandTick>2 || m_CommandId!=self.GetCid())
		{
			m_Inputs={};m_CommandTick=m_RecoveryUntil=-1;
			m_Intercept={};
			return;
		}
		if(tick==m_CommandTick)return;
		const auto actual=self.AvoidInput();
		m_Inputs.Observe(tick,actual);
		if(actual.m_Direction!=m_Command.m_Direction || actual.m_Hook!=m_Command.m_Hook ||
			actual.m_Jump!=m_Command.m_Jump)
		{
			m_RecoveryUntil=tick+32;
			if(!m_Inputs.Delay())m_Intercept={};
		}
	}
	// The swing must still reach a frozen teammate when it arrives.
	// Never infer a rescue from the timer expiring during the replay.
	bool QueuedRescue(CGameWorld &world,int id,int ally,int owner,int fire,
		Clock::time_point deadline,CNetObj_PlayerInput &out)
	{
		const int lag=m_Inputs.Delay();
		if(!lag || lag>5 || (fire&1) || m_LastFireTick==world.GameTick() ||
			Clock::now()>=deadline)return false;
		m_Sim.CopyWorldAvoid(&world);
		m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=id;
		m_Sim.m_AvoidStrikeTarget=ally;
		auto &cfg=m_Sim.m_WorldConfig;
		cfg.m_PredictEvents=false;
		cfg.m_PredictTiles=cfg.m_PredictDDRace=cfg.m_PredictWeapons=true;
		cfg.m_PredictFreeze=1;
		if(m_PeerCount)ApplyPeers();
		CNetObj_PlayerInput selected{};
		for(int j=-lag;j<8;++j)
		{
			if(Clock::now()>=deadline)return false;
			auto *a=m_Sim.GetCharacterById(id),*b=m_Sim.GetCharacterById(ally);
			if(!a || !b || (j<=0 && !Frozen(*b)))return false;
			auto cmd=j<0?m_Inputs.Pending(world.GameTick(),-j-1):selected;
			if(!j)
			{
				if(!a->AvoidHammerReady() || length(b->GetPos()-a->GetPos())>64.f ||
					m_Sim.m_AvoidStrikeConnected)return false;
				const float vx=a->Core()->m_Vel.x;
				const Action hit{vx>1.f?-1:vx<-1.f?1:0,0,0,true,b->GetPos()-a->GetPos()};
				cmd=Input(m_Sim,*a,b,hit,fire,true,owner,true);
				if(cmd.m_Fire==fire)return false;
				selected=cmd;
			}
			else if(j>0)
			{
				cmd.m_Direction=0;
				cmd.m_Fire=dummy_ai::Fire(selected.m_Fire,false,INPUT_STATE_MASK);
			}
			a->OnDirectInput(&cmd);
			if(!j && (!m_Sim.m_AvoidStrikeConnected || b->m_FreezeTime))return false;
			++m_Sim.m_GameTick;
			a->OnPredictedInput(&cmd);
			m_Sim.Tick();
			a=m_Sim.GetCharacterById(id);b=m_Sim.GetCharacterById(ally);
			if(!a || !b || Frozen(*a) || (j>=0 && Frozen(*b)) || m_Sim.m_AvoidTeleport ||
				m_Sim.m_AvoidAmbiguous || a->GameLayerClipped(a->GetPos()) || b->GameLayerClipped(b->GetPos()))return false;
		}
		out=selected;
		return true;
	}
	static Action InterceptMove(const Intercept &plan,CCharacter &self,CCharacter &peer,bool jumper,bool turned)
	{
		const auto pos=self.GetPos(),d=peer.GetPos()-pos;
		const int side=plan.side;
		const auto *k=self.Core();
		const auto &t=k->m_Tuning;
		const float speed=side*k->m_Vel.x;
		const float rem=side*(plan.edge-pos.x)-plan.reserve;
		const float accel=std::max(0.1f,float(t.m_AirControlAccel));
		const float stop=std::max(0.f,speed*(speed-accel)/(2.f*accel));
		int dir=rem>stop+speed+2.f?side:rem<stop+1.f?-side:0;
		if(rem<10.f)dir=rem>speed*2.f+2.f?side:rem<speed*2.f-1.f?-side:0;
		const float lead=-side*d.x;
		// Let a charging hammer close the gap. A forward jump too early
		// sacrifices ground acceleration, too late invites the swing.
		if(plan.bait)
		{
			const bool ground=self.IsGrounded();
			if(ground)
			{
				const float control=std::max(.1f,float(t.m_GroundControlAccel));
				const float stopX=speed*std::max(0.f,speed-control)/(2.f*control);
				dir=rem>stopX+speed+2.f?side:rem<stopX+1.f?-side:0;
				if(rem<14.f)dir=rem>speed*2.f+2.f?side:rem<speed*2.f-1.f?-side:0;
			}
			const float closing=side*peer.Core()->m_Vel.x-speed;
			const bool jump=ground && lead>0.f && lead<plan.takeoff+std::max(0.f,closing)*2.f;
			// Don't raise the attacker into our path on the crossover.
			const bool pull=plan.tug && lead>1.6f*peer.GetProximityRadius() && d.y<90.f;
			return {dir,jump,pull,false,d,true};
		}
		// Track a stationary upward caster from the side. Match the
		// rise early to keep the hammer horizontal and avoid passing under.
		if(plan.anchor && !plan.evade && !turned && !jumper && lead<10.f && !peer.AvoidInput().m_Direction)
		{
			const float radius=peer.GetProximityRadius();
			if(-lead<radius*.75f)dir=-side;
			else if(-lead<radius)dir=0;
			const bool rise=d.y<-3.f && (self.IsGrounded() || (k->m_Vel.y>=0.f && !(k->m_Jumped&2)));
			const bool swing=lead<-10.f && self.AvoidHammerReady() && length(d)<60.f;
			return {dir,rise,0,swing,d,true};
		}
		// With low headroom a terrain hook can cancel a long return
		// pull. Stay behind the opponent, track their height and keep
		// the hammer line clear until the next swing is available.
		if(plan.anchor && !plan.evade && !turned && !jumper && lead<-12.f && peer.AvoidInput().m_Direction==-side)
		{
			const bool strike=self.AvoidHammerReady() && length(d)<62.f;
			const bool rise=d.y<-22.f && (self.IsGrounded() || (k->m_Vel.y>=0.f && !(k->m_Jumped&2)));
			if(-lead<35.f && speed>side*peer.Core()->m_Vel.x)dir=-side;
			if(strike)return {dir,0,0,true,d,true};
			if(-lead>70.f && rem>stop+80.f && speed<12.f && k->HookedPlayer()<0)
			{
				const vec2 ray(side*std::min(rem-20.f,160.f),plan.ground-pos.y+22.f);
				if(self.Collision()->IntersectLineTeleHook(pos+normalize(ray)*42.f,pos+ray,nullptr,nullptr)==TILE_SOLID)
					return {dir,rise,1,false,ray,true};
			}
			return {dir,rise,0,false,d,true};
		}
		bool jump=self.IsGrounded() && (plan.evade?lead<100.f:jumper?
			lead>(plan.low?0.40f*t.m_HookLength:64.f):(lead>-100.f && lead<0.f && d.y>-25.f && (speed>=8.f || lead>-50.f || peer.AvoidInput().m_Hook)));
		// Avoid pulling the runner vertically into our own path. Leave
		// enough line for flight time and a possible direction change.
		// A low terrain anchor lets the runner accelerate even in the air.
		// Build ground speed before takeoff and tension the line earlier.
		if(plan.anchor && !plan.evade && lead<0.f && d.y>-35.f && self.IsGrounded())
		{
			const float jumpTicks=std::ceil((peer.GetProximityRadius()+std::abs(d.y))/
				std::max(1.f,float(t.m_GroundJumpImpulse)));
			const float relative=std::max(0.f,speed-side*peer.Core()->m_Vel.x);
			jump=-lead<(relative+t.m_HookDragAccel)*jumpTicks+peer.GetProximityRadius()*1.5f;
		}
		// A shallow floor hook after passing the opponent lets us build
		// horizontal speed before we need the hook for the return pull.
		if((plan.boost || (plan.anchor && !jumper)) && !plan.evade && !turned && lead>(plan.queued || (jumper && plan.low)?0.f:10.f) && lead<145.f && speed<10.f &&
			rem>stop+92.f && plan.ground-pos.y>22.f && k->HookedPlayer()<0 &&
			(k->m_HookState!=HOOK_GRABBED || side*(k->m_HookPos.x-pos.x)>48.f))
		{
			const vec2 ray(side*std::min(rem-24.f,150.f),plan.ground-pos.y+18.f);
			vec2 anchor;
			if(self.Collision()->IntersectLineTeleHook(pos+normalize(ray)*42.f,pos+ray,&anchor,nullptr)==TILE_SOLID)
				return {side,0,1,false,ray,true};
		}
		const float draw=t.m_HookLength*(turned?0.26f:plan.draw>0.f?plan.draw:plan.anchor?.32f:jumper?(plan.low?0.44f:0.63f):0.575f);
		// The hook button cannot switch a terrain attachment to a
		// player. Release once before casting on the return line.
		const bool terrain=(plan.queued || (plan.low && jumper)) &&
			k->m_HookState==HOOK_GRABBED && k->HookedPlayer()<0;
		const bool hook=!terrain && !plan.evade && (lead>draw || k->HookedPlayer()==peer.GetCid() ||
			k->m_HookState==HOOK_FLYING);
		// Clear the line again on the return swing, especially under
		// low ceilings where the first jump ends before the pull.
		if(hook && k->HookedPlayer()==peer.GetCid() && lead>0.f && lead<220.f && d.y>-70.f &&
			side*peer.Core()->m_Vel.x>3.f && k->m_Vel.y>=0.f &&
			(self.IsGrounded() || (plan.low && (jumper || plan.anchor) && lead<135.f && !(k->m_Jumped&2))))jump=true;
		// Leave room for the landing. Two collidable bodies within a
		// diameter can deflect one another after the freeze starts.
		const float closing=side*peer.Core()->m_Vel.x;
		const float edgeGap=side*(plan.edge-peer.GetPos().x);
		if(!plan.evade && closing>0.f && edgeGap<28.f &&
			(edgeGap<=0.f || (closing-accel)*closing/(2.f*accel)>edgeGap+2.f))
		{
			dir=-side;
			jump=false;
		}
		const bool strike=turned && closing<2.f && lead<-12.f && length(d)<63.f;
		return {dir,jump,hook && !strike,strike,d,true};
	}
	static void ChaseReply(CCharacter &actor,CCharacter &peer)
	{
		auto counter=peer.AvoidInput();
		const vec2 aim=actor.GetPos()-peer.GetPos();
		counter.m_Direction=aim.x>0?1:-1;
		counter.m_TargetX=int(aim.x*10.f);
		counter.m_TargetY=int(aim.y*10.f);
		counter.m_Fire=dummy_ai::Fire(peer.AvoidFire(),peer.AvoidHammerReady() && length(aim)<63.f,INPUT_STATE_MASK);
		peer.OnDirectInput(&counter);
		peer.OnPredictedInput(&counter);
	}
	// Compare a short pull to letting the pursuer run past. Simulate the
	// opponent turning back toward us, including the next hammer edge.
	// Use a complete landing only, never a partial rollout at the deadline.
	void PlanBait(CGameWorld &world,int local,int owner,int fire,Clock::time_point end)
	{
		auto &plan=m_Intercept;
		auto &map=*world.Collision();
		plan.planned=true;
		for(int variant=0;variant<4 && Clock::now()<end;++variant)
		{
			auto route=plan;
			route.tug=variant%2==0;
			route.takeoff=variant<2?120.f:65.f;
			m_Sim.CopyWorldAvoid(&world);
			m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=local;
			auto &cfg=m_Sim.m_WorldConfig;
			cfg.m_PredictEvents=false;
			cfg.m_PredictTiles=cfg.m_PredictDDRace=cfg.m_PredictWeapons=true;
			cfg.m_PredictFreeze=1;
			if(m_PeerCount)ApplyPeers();
			for(int i=0;i<42 && Clock::now()<end;++i)
			{
				auto *a=m_Sim.GetCharacterById(local),*b=m_Sim.GetCharacterById(plan.id);
				if(!a || !b)break;
				const auto step=InterceptMove(route,*a,*b,false,false);
				auto cmd=Input(m_Sim,*a,b,step,i?a->AvoidFire():fire,false,owner);
				ChaseReply(*a,*b);
				a->OnDirectInput(&cmd);
				++m_Sim.m_GameTick;
				a->OnPredictedInput(&cmd);
				m_Sim.Tick();
				a=m_Sim.GetCharacterById(local);b=m_Sim.GetCharacterById(plan.id);
				if(!a || !b || Frozen(*a) || a->GameLayerClipped(a->GetPos()) ||
					m_Sim.m_AvoidTeleport || m_Sim.m_AvoidAmbiguous || Allied(a->Core()->HookedPlayer()) ||
					TileRisk(map,a->GetPos()) || plan.side*(plan.edge-a->GetPos().x)<2.f)break;
				if(!Frozen(*b))continue;
				if(!b->GameLayerClipped(b->GetPos()) && OnFreeze(map,b->GetPos()) && !NeedsReturn(map,*b) && !RiskSoon(m_Sim,*a,5))
				{
					plan=route;
					return;
				}
				break;
			}
		}
	}
	bool InterceptStep(CGameWorld &world,CCharacter &self,CCharacter &peer,int owner,
		int fire,Clock::time_point deadline,CNetObj_PlayerInput &out,bool solo)
	{
		const int tick=world.GameTick(),id=peer.GetCid(),local=self.GetCid();
		const vec2 p=self.GetPos(),q=peer.GetPos(),delta=q-p;
		auto &plan=m_Intercept;
		auto *map=world.Collision();
		const auto input=peer.AvoidInput();
		const int lag=m_Inputs.PursuitDelay();
		if(lag && (input.m_Hook || m_Profiles[id].hook>0.06f || m_Profiles[id].lastJump>=0 ||
			HammerPressure(world,peer) || m_Profiles[id].turnPeriod || !input.m_Direction))
			return false;
		if(plan.id!=id || plan.queued!=(lag!=0) || tick<plan.last || tick-plan.last>1 || tick-plan.start>72 ||
			(!plan.evade && !input.m_Direction && !plan.anchor))plan={};
		if(plan.id<0)
		{
			if((!lag && (!self.IsGrounded() || std::abs(delta.y)>38.f || std::abs(delta.x)<20.f)) ||
				(lag && std::abs(delta.y)>160.f) ||
				std::abs(delta.x)>260.f || map->IntersectLine(p,q,nullptr,nullptr))return false;
			const int toward=lag?-input.m_Direction:delta.x>0?1:-1;
			const bool rush=input.m_Direction==-toward;
			// A newly acquired hammer can swing before the next snapshot.
			// Start outside its reach, but require pursuit to continue.
			const bool opening=m_ObserveId!=id && !input.m_Direction && !input.m_Hook && std::abs(delta.x)<110.f;
			bool chase=solo && !lag && (rush || opening) && peer.IsGrounded() &&
				peer.GetActiveWeapon()==WEAPON_HAMMER && std::abs(delta.x)<210.f;
			// A second reachable strip behind the opponent changes the
			// fight. Keep the central hammer line and the short defensive
			// dodge instead of conceding the bank to a feint.
			if(chase)
			{
				for(int j=1;j<=9;++j)
				{
					const vec2 point=q+vec2(toward*32.f*j,0.f);
					if(point.x<0.f || point.x>=map->GetWidth()*32.f || map->CheckPoint(point))break;
					if(OnFreeze(*map,point))
					{
						chase=false;
						break;
					}
				}
			}
			const bool close=peer.GetActiveWeapon()==WEAPON_HAMMER && std::abs(delta.x)<75.f &&
				(rush || (length(peer.Core()->m_Vel)<1.f && !input.m_Hook && peer.IsGrounded() && self.AvoidReload()==0 && m_Profiles[id].lastJump<0));
			const bool anchored=!lag && !input.m_Direction && input.m_Hook &&
				input.m_TargetY<0 && (toward>0?input.m_TargetX<0:input.m_TargetX>0);
			if(!chase && !close && !rush && !anchored)return false;
			for(int side:{-toward,toward})
			{
				const bool evade=side!=toward;
				if(evade ? (lag || (!close && !chase)) : ((!rush && !anchored) || m_Profiles[id].turnPeriod || HammerPressure(world,peer)))continue;
				const int row=int(p.y/32);
				const int reach=evade?(chase?7:4):11;
				for(int j=1;j<=reach;++j)
				{
					const int x=int(p.x/32)+side*j;
					if(x<0 || x>=map->GetWidth() || row<0 || row>=map->GetHeight())break;
					const auto tile=map->GetPos(row*map->GetWidth()+x);
					if(map->CheckPoint(tile))break;
					if(!OnFreeze(*map,tile))continue;
					const float edge=tile.x-16.f*side;
					if(side*(edge-p.x)<20.f || (!evade && side*(edge-q.x)<12.f))break;
					// An unconfirmed startup queue is insufficient evidence
					// for close braking at a hazard.
					if(lag && !m_Inputs.Delay() && side*(edge-p.x)<4.f*self.GetProximityRadius())break;
					// Low headroom cuts the arc short. Start the pull
					// sooner and keep the air jump for the return crossing.
					const float impulse=self.Core()->m_Tuning.m_GroundJumpImpulse;
					const float height=impulse*impulse/(2.f*std::max(0.1f,float(self.Core()->m_Tuning.m_Gravity)));
					const bool low=map->IntersectLine(p,p-vec2(0,height),nullptr,nullptr)!=0;
					if(anchored && !low)break;
					plan={id,side,tick,tick,edge,evade,low,!lag && low && input.m_Hook!=0,p.y};
					plan.bait=evade && chase;
					break;
				}
				if(plan.id>=0)break;
			}
			if(plan.id<0)return false;
		}
		if(lag && (plan.anchor || plan.evade || plan.side!=-input.m_Direction))return false;
		if(lag)
		{
			plan.queued=true;
			plan.draw=lag<=3?.41f:.36f;
			plan.boost=plan.planned=true;
		}
		plan.reserve=lag?(lag<=3?6.f:7.f):4.f;
		if(plan.evade)plan.reserve=plan.bait?9.f:15.f;
		if(plan.bait && (!solo || tick-plan.start>46 || (!input.m_Direction && tick-plan.start>=3) ||
			(plan.side*delta.x<-90.f &&
			input.m_Direction==-plan.side && plan.side*peer.Core()->m_Vel.x<0.f)))
		{
			plan={};
			return false;
		}
		if(plan.evade && !plan.bait && tick-plan.start>18)return false;
		// Yield to the joint threat search when another opponent can
		// interrupt the crossing or is already pulling us.
		for(int j=0;j<MAX_CLIENTS;++j)
		{
			auto *other=world.GetCharacterById(j);
			if(!other || j==local || j==id || Allied(j) || !self.CanCollide(j))continue;
			if(other->Core()->HookedPlayer()==local ||
				(!other->m_FreezeTime && distance(other->GetPos(),p)<100.f))return false;
		}
		if(!lag && plan.low && input.m_Hook && peer.Core()->m_HookState==HOOK_GRABBED &&
			peer.Core()->HookedPlayer()<0)plan.anchor=true;
		const bool jumper=m_Profiles[id].lastJump>=plan.start;
		// In a low corridor keep the body below the first crossing.
		// Delay the return jump and build a longer horizontal pull.
		if(jumper && plan.low && !plan.evade && !plan.anchor)
		{
			plan.draw=.60f;
			plan.boost=plan.planned=true;
		}
		const bool turned=m_Profiles[id].turnPeriod!=0;
		// Once the direction changes, switch back to forecasting the
		// reversal on a clear striking line, before the next reload.
		if(turned && !plan.evade && plan.side*(plan.edge-p.x)>64.f && plan.side*(q.x-p.x)>0.f)return false;
		// Once the runner passes, compare pull distances on the actual
		// geometry, including the low ceiling and our own braking arc.
		// Reserve time for the independent short safety check below.
		if(!plan.evade && !turned && !jumper && !plan.queued && !plan.planned &&
			tick>=plan.retry && plan.side*delta.x<0.f && !plan.anchor)
		{
			// One bounded retry after a cut-off. Never reuse a partially
			// evaluated controller or repeatedly exhaust a slow frame.
			const bool retried=plan.retry>=0;
			const auto limit=deadline-std::chrono::microseconds(100);
			const int depth=std::clamp(int(std::abs(plan.edge-p.x)/6.f)+20,28,58);
			float best=-1e30f;
			const bool forecast=m_Profiles[id].Likely(tick)==Forecast;
			for(int variant=0;variant<6 && Clock::now()<limit;++variant)
			{
				auto route=plan;
				route.boost=variant%2!=0;
				route.draw=variant<2?0.f:variant<4?.39f:.68f;
				m_Sim.CopyWorldAvoid(&world);
				m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=local;
				auto &future=m_Sim.m_WorldConfig;
				future.m_PredictEvents=false;
				future.m_PredictTiles=future.m_PredictDDRace=future.m_PredictWeapons=true;
				future.m_PredictFreeze=1;
				if(m_PeerCount)ApplyPeers();
				for(int j=0;j<depth && Clock::now()<limit;++j)
				{
					auto *a=m_Sim.GetCharacterById(local),*b=m_Sim.GetCharacterById(id);
					if(!a || !b)break;
					auto cmd=Input(m_Sim,*a,b,InterceptMove(route,*a,*b,jumper,false),j?a->AvoidFire():fire,false,owner);
					a->OnDirectInput(&cmd);
					if(forecast && !Frozen(*b))React(*b,*a,Forecast,j);
					++m_Sim.m_GameTick;
					a->OnPredictedInput(&cmd);
					m_Sim.Tick();
					a=m_Sim.GetCharacterById(local);b=m_Sim.GetCharacterById(id);
					if(!a || !b || Frozen(*a) || a->GameLayerClipped(a->GetPos()) ||
						m_Sim.m_AvoidTeleport || m_Sim.m_AvoidAmbiguous ||
						Allied(a->Core()->HookedPlayer()) || plan.side*(plan.edge-a->GetPos().x)<1.f)break;
					const bool caught=Frozen(*b) && OnFreeze(*map,b->GetPos());
					if(caught || j+1==depth)
					{
						const float score=caught?1000.f-j+(NeedsReturn(*map,*b)?0.f:200.f):
							-std::abs(plan.edge-b->GetPos().x)+plan.side*b->Core()->m_Vel.x*3.f;
						if(score>best){best=score;plan=route;}
						break;
					}
				}
			}
			plan.planned=best>-1e29f || retried;
			if(!plan.planned)plan.retry=tick+2;
		}
		if(plan.bait && !plan.planned)
			PlanBait(world,local,owner,fire,deadline-std::chrono::microseconds(150));
		auto move=InterceptMove(plan,self,peer,jumper,turned);
		if(plan.evade && !plan.bait && plan.start==tick)move.dir=0;
		out=Input(world,self,&peer,move,fire,false,owner);
		// The usual proximity penalty would reject a safe braking line.
		// Replay the controller itself on the real tiles. Check both the
		// initial move and each subsequent course correction for collisions.
		m_Sim.CopyWorldAvoid(&world);
		m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=local;
		auto &cfg=m_Sim.m_WorldConfig;
		cfg.m_PredictEvents=false;
		cfg.m_PredictTiles=cfg.m_PredictDDRace=cfg.m_PredictWeapons=true;
		cfg.m_PredictFreeze=1;
		if(m_PeerCount)ApplyPeers();
		// Only reconstruct packets we actually issued. Evaluate the new
		// direction and aim at their expected application time. A delayed
		// crossing never schedules a speculative hammer edge.
		for(int t=-lag;t<10;++t)
		{
			if(Clock::now()>=deadline)return false;
			auto *a=m_Sim.GetCharacterById(local),*b=m_Sim.GetCharacterById(id);
			if(!a || !b)return false;
			auto in=t<0?m_Inputs.Pending(tick,-t-1):out;
			if(t>=0 && (t || lag))
			{
				auto step=InterceptMove(plan,*a,*b,jumper,turned);
				if(lag)step.swing=false;
				in=Input(m_Sim,*a,b,step,t?a->AvoidFire():fire,false,owner);
				if(!t)out=in;
			}
			a->OnDirectInput(&in);
			if(turned && !plan.evade && !Frozen(*b))
				React(*b,*a,Forecast,t+lag);
			if(plan.evade && !Frozen(*b))ChaseReply(*a,*b);
			++m_Sim.m_GameTick;
			a->OnPredictedInput(&in);
			m_Sim.Tick();
			a=m_Sim.GetCharacterById(local);
			if(!a || Frozen(*a) || OnFreeze(*map,a->GetPos()) || a->GameLayerClipped(a->GetPos()) ||
				m_Sim.m_AvoidTeleport || m_Sim.m_AvoidAmbiguous ||
				Allied(a->Core()->HookedPlayer()) || plan.side*(plan.edge-a->GetPos().x)<(lag?2.f:1.f))return false;
		}
		if(out.m_Fire!=fire)m_LastFireTick=tick;
		plan.last=tick;
		m_Status=lag?"ATTACK: queued intercept":plan.bait?"ATTACK: lure":plan.evade?"DEFEND: sidestep":"ATTACK: intercept";
		// Attribute the next transition to this target, even if we
		// bypassed the main combat planner during a target switch.
		m_LastTarget=m_ObserveId=id;
		m_ObserveTick=tick;
		m_ObserveDistance=length(delta);
		m_ObserveHazard=FreezeDistance(*map,q);
		m_LastMode=dummy_ai::Aggressive;m_LastRescue=false;
		m_ObservedKind=out.m_Hook?1:3;
		m_CombatTick=tick;m_CombatPower=-1;
		return true;
	}
	// RiskSoon is ballistic. A terrain hook changes both components of
	// velocity, and re-firing requires a released input in between.
	CAvoid::Impulses m_Shocks;
	struct AirPlan
	{
		int tick=-1,id=-1,swingId=-1,swingTick=-1;
		std::array<vec2,32> pos{},velocity{};
		std::array<int,32> hook{};
		std::array<CNetObj_PlayerInput,32> input{};
	} m_Air;
	bool Flight(CGameWorld &world,CCharacter &self,CNetObj_PlayerInput &out,Clock::time_point end)
	{
		const auto original=out;
		const int id=self.GetCid();
		const auto k=self.Core();
		const int along=k->m_Vel.x<0?-1:1;
		const bool attached=k->m_HookState==HOOK_GRABBED;
		const int age=world.GameTick()-m_Air.tick;
		if(m_Air.id==id && age>0 && age<32 && distance(m_Air.pos[age],self.GetPos())<1.5f &&
			distance(m_Air.velocity[age],k->m_Vel)<0.5f && m_Air.hook[age]==k->m_HookState)
		{
			const auto &in=m_Air.input[age];
			out.m_Direction=in.m_Direction;out.m_Jump=in.m_Jump;out.m_Hook=in.m_Hook;
			out.m_TargetX=in.m_TargetX;out.m_TargetY=in.m_TargetY;
			return true;
		}
		m_Air.id=-1;
		const int horizon=(k->m_Jumped&2)?32:24;
		int best=-1;
		auto replay=[&](CNetObj_PlayerInput in,int drop,int recast){
			if(Clock::now()>=end)return false;
			m_Sim.CopyWorldAvoid(&world);
			m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=id;
			auto &cfg=m_Sim.m_WorldConfig;
			cfg.m_PredictEvents=false;
			cfg.m_PredictTiles=cfg.m_PredictDDRace=cfg.m_PredictWeapons=true;
			cfg.m_PredictFreeze=1;
			const auto first=in;
			for(int t=0;t<horizon;++t)
			{
				auto *actor=m_Sim.GetCharacterById(id);
				if(!actor || Clock::now()>=end)return false;
				if(t==drop)in.m_Hook=0;
				if(t==recast)in.m_Hook=1;
				if(t)in.m_Jump=0;
				m_Air.pos[t]=actor->GetPos();m_Air.input[t]=in;
				m_Air.velocity[t]=actor->Core()->m_Vel;m_Air.hook[t]=actor->Core()->m_HookState;
				actor->OnDirectInput(&in);
				++m_Sim.m_GameTick;
				actor->OnPredictedInput(&in);
				m_Sim.Tick();
				actor=m_Sim.GetCharacterById(id);
				if(!actor || m_Sim.m_AvoidAmbiguous || m_Sim.m_AvoidTeleport ||
					actor->Core()->HookedPlayer()>=0)return false;
				if(Frozen(*actor) || actor->GameLayerClipped(actor->GetPos()))
				{
					if(t>best){best=t;out=first;}
					return false;
				}
			}
			if(best>=0 && horizon==32){m_Air.id=id;m_Air.tick=world.GameTick();}
			best=horizon;out=first;
			return true;
		};
		if(replay(original,-1,-1) || best<0)return false;
		const int initial=best;
		for(int dir:{along,-along,0})
		{
			if(Clock::now()>=end)break;
			auto in=original;
			in.m_Jump=0;
			in.m_Direction=dir;
			in.m_Hook=attached;
			if(replay(in,-1,-1))break;
			in.m_Hook=0;
			if(replay(in,-1,-1))break;
			if(attached && dir==along)
			{
				in.m_Hook=1;
				if(replay(in,3,-1) || replay(in,6,-1) || replay(in,10,-1))break;
			}
			in.m_TargetX=dir*120;in.m_TargetY=k->m_Vel.y<0?300:-300;
			in.m_Hook=k->m_HookState==HOOK_IDLE;
			if(replay(in,-1,1))break;
			in.m_TargetX=dir*315;
			if(dir && replay(in,-1,1))break;
		}
		return best>initial;
	}
	// Local kinodynamic search. The map suggests a corridor, but only
	// movements reached by complete DDNet replays compete for selection.
	struct RouteMemory
	{
		int id=-1,tick=-1,since=-1,failed=0,until=-1;
		vec2 origin{},goal{};
	} m_Travel;
	bool Traverse(CGameWorld &world,CCharacter &self,vec2 goal,int owner,int fire,
		Clock::time_point end,CNetObj_PlayerInput &out)
	{
		const auto pos=self.GetPos();
		const int tick=world.GameTick(),id=self.GetCid();
		auto &map=*world.Collision();
		auto &state=m_Travel;
		if(Clock::now()>=end || distance(goal,pos)<28.f)return false;
		if(state.id!=id || tick<state.tick || tick-state.tick>5 || distance(state.goal,goal)>96.f)
			state={id,tick,tick,0,-1,pos,goal};
		state.tick=tick;
		state.goal=goal;
		if(distance(pos,state.origin)>24.f)
		{
			if(distance(pos,goal)<distance(state.origin,goal)-12.f)
			{state.failed=0;state.until=-1;}
			state.origin=pos;state.since=tick;
		}
		else if(tick-state.since>=12)
		{
			state.failed=m_Command.m_Direction;
			state.until=tick+16;
			state.since=tick;
		}
		const bool wall=map.IntersectLine(pos,goal,nullptr,nullptr)!=0;
		const vec2 corner=wall?Navigation(map,pos,goal):goal;
		const int toward=goal.x<pos.x?-1:1;
		const int dir=std::abs(corner.x-pos.x)>8.f?(corner.x<pos.x?-1:1):toward;
		const auto *k=self.Core();
		const bool rise=corner.y<pos.y-18.f || goal.y<pos.y-64.f ||
			map.CheckPoint(pos+vec2(dir*56,0));
		const int depth=std::clamp(int(4+distance(pos,goal)/24.f),10,20);
		const int brake=std::abs(k->m_Vel.x)<1.f?0:k->m_Vel.x>0?-1:1;
		float best=-1e30f;
		auto search=[&](int side,bool jump,bool hook,int aim,int release){
			if(Clock::now()>=end)return;
			const vec2 ray(aim,-256);
			if(hook && k->m_HookState==HOOK_IDLE)
			{
				const vec2 unit=normalize(ray);
				if(map.IntersectLineTeleHook(pos+unit*42.f,pos+unit*float(k->m_Tuning.m_HookLength),
					nullptr,nullptr)!=TILE_SOLID)return;
			}
			const Action first{side,jump,hook,false,ray};
			const int exitDir=wall && state.until>=tick && hook?dir:side;
			const CombatPlan plan{first,{exitDir,0,0,false,ray},release,0};
			const auto replay=Trial(world,id,-1,owner,dummy_ai::Guardian,false,first,
				depth,m_Follow,fire,end,&plan,Observed,corner,true);
			if(!replay.complete || replay.score<=-10000.f)return;
			auto *next=m_Sim.GetCharacterById(id);
			if(!next || m_Sim.m_AvoidTeleport || RiskSoon(m_Sim,*next,4))return;
			const auto at=next->GetPos();
			const float progress=distance(pos,goal)-distance(at,goal);
			const float approach=distance(pos,corner)-distance(at,corner);
			const bool clear=!map.IntersectLine(at,goal,nullptr,nullptr);
			const float height=rise?std::min(pos.y-at.y,std::max(32.f,pos.y-goal.y)):0.f;
			float score=progress+(wall?approach*.55f:0.f)+height*.6f;
			if(wall && clear)score+=128.f;
			if(wall && distance(pos,at)<10.f)score-=64.f;
			if(state.until>=tick && state.failed==side && !clear)score-=96.f;
			if(score<=best)return;
			const auto packet=Input(world,self,nullptr,first,fire,true,owner);
			if(hook && !packet.m_Hook)return;
			out=packet;
			best=score;
		};
		const bool jump=rise && !(k->m_Jumped&1) && (self.IsGrounded() || k->m_Vel.y>=0.f);
		const bool stalled=state.until>=tick && wall;
		const int forward=stalled && state.failed==dir?-dir:dir;
		search(forward,jump,false,0,1);
		if(stalled)
		{
			// Back up to gain clearance beneath an overhang and steer
			// around the corner after release. Recheck the full arc.
			search(-dir,jump,true,-dir*160,depth/3);
			search(0,jump,true,dir*96,depth/2);
		}
		if(rise)
		{
			search(dir,jump,true,0,depth/2);
			search(dir,jump,true,dir*160,depth-1);
			if(forward!=-dir)search(-dir,jump,false,0,1);
		}
		if(jump || forward!=dir)search(dir,false,false,0,1);
		if(brake!=dir && (jump || (brake!=forward && (!rise || brake!=-dir))))
			search(brake,false,false,0,1);
		return best>-1e29f;
	}

	struct Crossing
	{
		int tick=-1,id=-1,side=0,second=0;
		float bank=0.f;
		int target=-1,duration=0,cast=-1,release=-1,launch=0;
	} m_Crossing;
	std::array<vec2,65> m_CrossingPath{},m_CrossingSpeed{},m_CrossingPeer{};
	bool m_LandingVerified=false;

	// An unobstructed ray is not a path. Test each jump through touchdown
	// on the far bank before leaving solid ground. Revoke on interruption.
	bool Approach(CGameWorld &world,CCharacter &self,CCharacter &target,int ownerId,bool guardian,
		int fire,Clock::time_point end,CNetObj_PlayerInput &out)
	{
		const auto pos=self.GetPos(),delta=target.GetPos()-pos;
		const int tick=world.GameTick(),id=self.GetCid(),side=delta.x>0?1:-1;
		const auto &t=*world.GetTuning(self.GetOverriddenTuneZone());
		auto &map=*world.Collision();
		auto move=[&](int dir,int jump){
			const int phase=tick-m_Crossing.tick;
			const bool hook=m_Crossing.cast>=0 && phase>=m_Crossing.cast && phase<m_Crossing.release;
			out=Input(world,self,&target,{dir,jump,hook,false,delta,true},fire,guardian,ownerId);
			return true;
		};
		const int age=tick-m_Crossing.tick;
		if(m_Crossing.tick>=0 && m_Crossing.id==id && m_Crossing.target==target.GetCid() &&
			age>=0 && age<m_Crossing.duration && distance(pos,m_CrossingPath[age])<2.f &&
			distance(self.Core()->m_Vel,m_CrossingSpeed[age])<.75f &&
			(m_Crossing.cast<0 || distance(target.GetPos(),m_CrossingPeer[age])<6.f))
		{
			m_LandingVerified=true;
			return move(m_Crossing.side,age==m_Crossing.launch || age==m_Crossing.second);
		}
		m_Crossing={};
		if(!self.IsGrounded() || std::abs(delta.x)<100.f || std::abs(delta.y)>128.f)return false;
		const float speed=std::max(0.f,side*self.Core()->m_Vel.x);
		const float stop=speed*speed/(2.f*std::max(0.1f,float(t.m_GroundControlAccel)))+speed*2.f+22.f;
		const float scan=std::min(std::abs(delta.x),std::min(640.f,stop+96.f));
		// Check the support and the fall corridor at half-tile intervals.
		bool gap=false;
		float edge=0.f,bank=0.f;
		for(float x=8.f;x<=std::min(640.f,std::abs(delta.x));x+=16.f)
		{
			if(!gap && x>scan)break;
			const vec2 at=pos+vec2(side*x,0);
			if(map.CheckPoint(at))break;
			if(map.CheckPoint(at+vec2(0,20)))
			{
				if(!gap)continue;
				bank=at.x+side*16.f;
				break;
			}
			if(!gap)
			{
				for(float y=16.f;y<=128.f;y+=16.f)
				{
					const vec2 below=at+vec2(0,y);
					if(map.CheckPoint(below))break;
					if(TileRisk(map,below)){gap=true;edge=x;break;}
				}
			}
		}
		if(!gap || edge>stop+36.f)return false;
		// If there is no headroom, build horizontal momentum on the
		// approach using a shallow line into the near bank. Only accelerate
		// while a failed crossing can still be stopped on this platform.
		if(bank && std::abs(bank-pos.x)>t.m_HookLength && map.CheckPoint(pos-vec2(0,32)) &&
			edge>stop+8.f && edge>60.f && speed<t.m_HookDragSpeed &&
			self.Core()->m_HookState==HOOK_IDLE)
		{
			const vec2 ray(side*(edge-20.f),20.f);
			if(map.IntersectLineTeleHook(pos+normalize(ray)*42.f,pos+ray,nullptr,nullptr)==TILE_SOLID)
			{
				const Action dash{side,0,1,false,ray};
				const CombatPlan pulse{dash,{-side,0,0,false,ray},1,0};
				const auto trial=Trial(world,id,-1,ownerId,dummy_ai::Guardian,false,dash,14,m_Follow,fire,end,&pulse);
				if(trial.complete && trial.score>-10000.f && m_Sim.GetCharacterById(id) && m_Sim.GetCharacterById(id)->IsGrounded())
				{
					out=Input(world,self,nullptr,dash,fire,true,ownerId);
					return true;
				}
			}
		}
		// Try a throw from the last braking position before committing
		// to a crossing. Combat can still close this gap on solid ground.
		const auto launch=pos+vec2(side*std::max(0.f,edge-stop),0);
		const float flight=std::min(8.f,distance(launch,target.GetPos())/std::max(1.f,float(t.m_HookFireSpeed)));
		const auto intercept=target.GetPos()+target.Core()->m_Vel*flight;
		// DDNet checks the clipped final hook segment against the tee's
		// radius. Leave half that radius for lateral motion and rounding.
		const bool reachable=t.m_PlayerHooking && !self.Core()->m_HookHitDisabled && t.m_HookLength>0.f &&
			self.CanCollide(target.GetCid()) && distance(launch,intercept)<t.m_HookLength+target.GetProximityRadius()*0.5f &&
			!map.IntersectLineTeleHook(launch,intercept,nullptr,nullptr);
		if(reachable || self.Core()->HookedPlayer()==target.GetCid())return false;
		if(bank && speed>1.f)
		{
			// A running takeoff retains ground speed. Under a low roof save
			// the jump until the falling arc, then clear the lip from below.
			const float gravity=std::max(.1f,float(t.m_Gravity));
			const float accel=std::max(.1f,float(t.m_GroundControlAccel));
			const float run=std::max(speed,float(t.m_GroundControlSpeed));
			const bool wide=std::abs(bank-pos.x)>float(t.m_HookLength);
			const int steps=std::clamp(int(std::ceil(edge/run)),1,16);
			const int fall=std::clamp(int(std::sqrt(2.f*32.f/gravity)),3,20);
			const bool low=map.CheckPoint(pos-vec2(0,32));
			const bool sprint=wide && speed+steps*accel>=run;

			// Pull a passive defender off the far lip during the crossing.
			// A lower ceiling may require an earlier air jump. Simulate
			// through landing, including recoil, before committing.
			const bool draw=!guardian && !Frozen(target) && length(target.Core()->m_Vel)<1.f &&
				std::abs(bank-pos.x)>t.m_HookLength && g_Config.m_ClAvoidDummyCombo;
			// A safe touchdown is a fallback. With time left prefer an
			// equally safe arc that actually displaces the defender. Do not
			// overwrite a finished replay with a partial alternative.
			std::array<vec2,65> positions{},velocities{},peers{};
			for(int attempt=0;attempt<(sprint?6:0)+(draw?8:4);++attempt)
			{
				if(Clock::now()>=end)break;
				const int jumps[]={0,16,24,11};
				const bool coast=sprint && attempt<6;
				const int index=coast?attempt:attempt-(sprint?6:0);
				const int launch=coast?(low?steps:-1):0;
				const int second=coast?steps+fall+(low?3:-3)+(index%3==1?2:index%3==2?-2:0):jumps[index%4];
				const bool cast=draw && index<(coast?3:4);
				if(m_LandingVerified && !cast)continue;
				int start=-1,release=-1;
				m_Sim.CopyWorldAvoid(&world);
				m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=id;
				auto &cfg=m_Sim.m_WorldConfig;
				cfg.m_PredictEvents=false;
				cfg.m_PredictTiles=cfg.m_PredictDDRace=cfg.m_PredictWeapons=true;
				cfg.m_PredictFreeze=1;
				auto in=Input(world,self,&target,{side,1,0,false,delta},fire,guardian,ownerId);
				for(int j=0;j<int(positions.size()) && Clock::now()<end;++j)
				{
					auto *actor=m_Sim.GetCharacterById(id);
					if(!actor)break;
					positions[j]=actor->GetPos();
					velocities[j]=actor->Core()->m_Vel;
					in.m_Jump=j==launch || j==second;
					if(cast)
					{
						auto *peer=m_Sim.GetCharacterById(target.GetCid());
						if(!peer)break;
						const vec2 ray=peer->GetPos()-actor->GetPos();
						peers[j]=peer->GetPos();
						const float flightTicks=std::floor((t.m_HookLength-self.GetProximityRadius()*1.5f)/std::max(1.f,float(t.m_HookFireSpeed)));
						const float lead=coast?run*flightTicks+peer->GetProximityRadius()*.8f:0.f;
						if(start<0 && length(ray)<t.m_HookLength+lead)start=j;
						if(start>=0 && release<0 && (side*(peer->GetPos().x-bank)<-35.f ||
							(!coast && side*peer->Core()->m_Vel.x<-13.f)))release=j;
						const bool hook=start>=0 && release<0;
						in=Input(m_Sim,*actor,peer,{side,in.m_Jump,hook,false,ray,true},
							actor->AvoidFire(),false,ownerId);
						if(hook && !in.m_Hook)break;
					}
					actor->OnDirectInput(&in);
					++m_Sim.m_GameTick;
					actor->OnPredictedInput(&in);
					m_Sim.Tick();
					actor=m_Sim.GetCharacterById(id);
					if(!actor || Frozen(*actor) || TileRisk(map,actor->GetPos()) ||
						m_Sim.m_AvoidAmbiguous || m_Sim.m_AvoidTeleport || actor->GameLayerClipped(actor->GetPos()))break;
					if(j>1 && actor->IsGrounded() && (!coast || j>steps+1))
					{
						if(side*(actor->GetPos().x-bank)<(coast?-28.f:0.f) || RiskSoon(m_Sim,*actor,5))break;
						if(cast && (start<0 || (release<0 && (!coast || actor->Core()->HookedPlayer()!=target.GetCid()))))break;
						if(cast && release<0)release=j+1;
						auto *other=m_Sim.GetCharacterById(target.GetCid());
						const bool caught=cast && other && Frozen(*other);
						if(m_LandingVerified && !caught)break;
						m_Crossing={tick,id,side,second,bank,target.GetCid(),j+1,start,release,launch};
						std::copy_n(positions.begin(),j+1,m_CrossingPath.begin());
						std::copy_n(velocities.begin(),j+1,m_CrossingSpeed.begin());
						if(cast)std::copy_n(peers.begin(),j+1,m_CrossingPeer.begin());
						m_LandingVerified=true;
						if(!cast || caught)return move(side,launch==0);
						break;
					}
				}
			}
			if(m_LandingVerified)return move(m_Crossing.side,m_Crossing.launch==0);
		}
		// Keep approaching a safe firing position, but never accelerate
		// past the last braking point when the landing hasn't been proved.
		return move(edge>stop?side:speed>1.f?-side:0,0);
	}

	// Every replay starts from the same snapshot. Existing hooks and movement
	// of all other tees continue in DDNet, even during a rescue or a duel.
	bool Guard(CGameWorld &world,CCharacter &self,CCharacter *target,int ownerId,int task,bool rescue,
		const Pressure &field,const ThreatSet *group,int fire,Clock::time_point end,CNetObj_PlayerInput &out)
	{
		const bool pressure=field.pulls || field.reset;
		const auto pos=self.GetPos();
		const int id=self.GetCid(),targetId=target?target->GetCid():-1;
		const bool guardian=task==dummy_ai::Guardian;
		// Opposing hooks can cancel. Brake existing momentum when there
		// is no lateral resultant instead of always walking right.
		const int away=group && std::abs(field.drag)<0.01f && field.pulls>1 ?
			(self.Core()->m_Vel.x>0.f?-1:self.Core()->m_Vel.x<0.f?1:0):field.drag>0.f?-1:1;
		const int brake=self.Core()->m_Vel.x>1.f?-1:self.Core()->m_Vel.x<-1.f?1:0;
		const auto original=out;
		auto *caster=world.GetCharacterById(field.caster);
		auto *nearby=world.GetCharacterById(field.melee);
		float best=-1e30f;
		bool changed=false;
		struct Probe {CNetObj_PlayerInput packet; int hold; bool anchor;};
		std::array<Probe,16> seen;
		int used=0;
		auto check=[&](CNetObj_PlayerInput command,int hold,bool originalPlan,bool anchor=false){
			// The original plan has a separate continuity bonus. Only
			// suppress identical alternatives with the same continuation.
			if(!originalPlan)
			{
				for(int j=0;j<used;++j)
				{
					const auto &prev=seen[j];
					const auto &a=prev.packet;
					if(prev.hold==hold && prev.anchor==anchor && a.m_Direction==command.m_Direction &&
						a.m_Hook==command.m_Hook && a.m_Jump==command.m_Jump && a.m_Fire==command.m_Fire &&
						a.m_TargetX==command.m_TargetX && a.m_TargetY==command.m_TargetY &&
						a.m_WantedWeapon==command.m_WantedWeapon)return;
				}
				if(used<int(seen.size()))seen[used++]={command,hold,anchor};
			}
			if(Clock::now()>=end)return;
			m_Sim.CopyWorldAvoid(&world);
			m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=id;
			m_Sim.m_AvoidStrikeTarget=targetId;
			auto &cfg=m_Sim.m_WorldConfig;
			cfg.m_PredictEvents=false;
			cfg.m_PredictTiles=cfg.m_PredictDDRace=cfg.m_PredictWeapons=true;
			cfg.m_PredictFreeze=1;
			if(m_PeerCount)ApplyPeers();
			auto in=command;
			bool hit=false;
			for(int t=0;t<12;++t)
			{
				if(Clock::now()>=end)return;
				auto *actor=m_Sim.GetCharacterById(id);
				if(!actor)return;
				if(t>=hold)
				{
					in.m_Hook=in.m_Jump=0;
					const float vx=actor->Core()->m_Vel.x;
					in.m_Direction=pressure?away:vx>1.f?-1:vx<-1.f?1:0;
				}
				if(t)in.m_Fire=dummy_ai::Fire(actor->AvoidFire(),false,INPUT_STATE_MASK);
				if(t && anchor && t<hold)
				{
					const Action thrust{away,0,1,false,vec2(float(away),0.22f)};
					in=Input(m_Sim,*actor,m_Sim.GetCharacterById(targetId),thrust,actor->AvoidFire(),guardian,ownerId,rescue);
				}
				actor->OnDirectInput(&in);
				if(group)CounterGroup(*actor,*group,t);
				else if(field.reset && t>=2 && g_Config.m_ClAvoidDummyCombatPredict)
				{
					auto *puller=m_Sim.GetCharacterById(field.caster);
					if(puller && !Frozen(*puller))
					{
						const vec2 d=actor->GetPos()-puller->GetPos();
						const auto aim=avoid_hammer::Toward(d.x,d.y);
						auto hook=puller->AvoidInput();
						hook.m_Hook=1;hook.m_TargetX=aim.x;hook.m_TargetY=aim.y;
						puller->OnPredictedInput(&hook);
					}
				}
				// Don't replace a caster's held hook with a synthetic jump.
				auto *enemy=m_Sim.GetCharacterById(field.melee);
				if(!group && enemy && g_Config.m_ClAvoidDummyCounter && !Frozen(*enemy) &&
					enemy->AvoidHammerReady() && distance(enemy->GetPos(),actor->GetPos())<61.f)
				{
					auto strike=enemy->AvoidInput();
					const auto d=actor->GetPos()-enemy->GetPos();
					const auto aim=avoid_hammer::Toward(d.x,d.y);
					strike.m_TargetX=aim.x;strike.m_TargetY=aim.y;
					strike.m_Fire=dummy_ai::Fire(enemy->AvoidFire(),true,INPUT_STATE_MASK);
					enemy->OnDirectInput(&strike);
				}
				++m_Sim.m_GameTick;
				actor->OnPredictedInput(&in);
				m_Sim.Tick();
				actor=m_Sim.GetCharacterById(id);
				if(!actor || m_Sim.m_AvoidAmbiguous || m_Sim.m_AvoidTeleport)return;
				const int held=actor->Core()->HookedPlayer();
				if(held>=0 && ((guardian && (!rescue || held!=targetId)) ||
					dummy_ai::ProtectedHook(held,targetId,rescue,Allied(held))))return;
				if(Frozen(*actor) || actor->GameLayerClipped(actor->GetPos()) ||
					OnFreeze(*world.Collision(),actor->GetPos()))
				{
					const float score=-10000.f+float(t)-(pressure && command.m_Jump?4.f:0.f);
					if(score>best){best=score;out=command;changed=!originalPlan;}
					return;
				}
				hit|=m_Sim.m_AvoidStrikeConnected;
			}
			auto *actor=m_Sim.GetCharacterById(id);
			auto *goal=m_Sim.GetCharacterById(targetId);
			const auto at=actor->GetPos();
			const float room=FreezeDistance(*world.Collision(),at);
			float score=std::min(room,120.f)+(originalPlan?36.f:0.f);
			if(RiskSoon(m_Sim,*actor,5))score-=300.f;
			if(anchor)score-=25.f;
			if(pressure && !rescue)score+=std::clamp(away*(at.x-pos.x+actor->Core()->m_Vel.x*3.f),-80.f,60.f);
			if(group)
			{
				if(room<48.f && field.pulls && RiskSoon(m_Sim,*actor,8))score-=600.f;
				for(int j=0;j<group->size;++j)
				{
					auto *peer=m_Sim.GetCharacterById(group->top[j].id);
					if(!peer)continue;
					if(Frozen(*peer))score+=OnFreeze(*world.Collision(),peer->GetPos())?260.f:90.f;
					else
					{
						if(peer->Core()->HookedPlayer()==id)score-=35.f;
						if(actor->Core()->HookedPlayer()==peer->GetCid())score+=40.f;
						// Account for every opponent moved by the same impact,
						// including those outside the selected target's lane.
						if(!guardian && dummy_ai::Tapped(fire,command.m_Fire))
						{
							auto *before=world.GetCharacterById(peer->GetCid());
							const auto center=avoid_hammer::Center({command.m_TargetX,command.m_TargetY},self.GetProximityRadius());
							if(before && avoid_hammer::InCircle(center,before->GetPos().x-pos.x,before->GetPos().y-pos.y,
								self.GetProximityRadius()*.5f+before->GetProximityRadius()))
							{
								const float oldRoom=FreezeDistance(*world.Collision(),before->GetPos());
								const float newRoom=FreezeDistance(*world.Collision(),peer->GetPos());
								score+=std::clamp(oldRoom-newRoom,-60.f,60.f);
							}
						}
					}
				}
				if(hit)score+=90.f;
			}
			if(hit)score+=40.f;
			if(pressure && self.IsGrounded() && command.m_Jump)score-=150.f;
			if(caster && !rescue)
			{
				auto *puller=m_Sim.GetCharacterById(field.caster);
				if(puller && Frozen(*puller))score+=180.f;
				else if(actor->Core()->HookedPlayer()==field.caster)score+=45.f;
				if(!actor->IsGrounded() && away*actor->Core()->m_Vel.x<-1.f)score-=95.f;
				if(command.m_Jump)score-=95.f;
				if(!actor->IsGrounded() && room<100.f)score-=120.f;
			}
			if(rescue && goal && target)
			{
				score+=std::clamp(distance(pos,target->GetPos())-distance(at,goal->GetPos()),-40.f,40.f);
				if(!Frozen(*goal))score+=100.f;
				if(actor->Core()->HookedPlayer()==targetId)score+=60.f;
				if(originalPlan && room>35.f)score+=80.f;
			}
			if(score>best){best=score;out=command;changed=!originalPlan;}
		};
		if(group && !guardian && self.AvoidHammerReady())
			for(int j=0;j<group->size && Clock::now()<end;++j)
			{
				auto *peer=world.GetCharacterById(group->top[j].id);
				const auto d=peer->GetPos()-pos;
				if(length(d)>=63.f)continue;
				const Action repel{pressure?away:brake,0,0,true,d};
				auto strike=Input(world,self,peer,repel,fire,false,ownerId);
				// Fire() sends press and release together (+2, including
				// wraparound). Its final low bit is zero on a valid swing.
				if(!dummy_ai::Tapped(fire,strike.m_Fire))continue;
				check(strike,4,false);
				// Sweep an overlapping pair with one safe aim. The final
				// packet still passes the ally and frozen-target filters.
				for(int k=j+1;k<group->size && Clock::now()<end;++k)
				{
					auto *second=world.GetCharacterById(group->top[k].id);
					const auto other=second->GetPos()-pos;
					if(length(other)>=63.f || length(d+other)<1.f)continue;
					const auto mid=avoid_hammer::Toward(d.x+other.x,d.y+other.y);
					const vec2 ray(mid.x,mid.y);
					if(!CanSwing(world,self,*peer,ray,false,ownerId) ||
						!CanSwing(world,self,*second,ray,false,ownerId))continue;
					auto sweep=strike;
					sweep.m_TargetX=mid.x;sweep.m_TargetY=mid.y;
					check(sweep,4,false);
					break;
				}
			}
		if(pressure && self.Core()->m_HookState!=HOOK_IDLE && !rescue)
		{
			// A neutral frame sheds speed on ground and releases a stale
			// player hook before the terrain shot on the following tick.
			const Action release{0,0,0,true,target?target->GetPos()-pos:vec2(0,-1)};
			check(Input(world,self,target,release,fire,guardian,ownerId,rescue),12,false,true);
		}
		check(original,rescue?10:pressure?8:3,true);
		if(!changed && ((rescue && best>0.f) || (best>=80.f && !pressure)))return false;
		const int escape=pressure?away:brake;
		auto tryMove=[&](int dir,int jump,int hook,vec2 aim,int hold){
			if(Clock::now()>=end)return;
			Action action{dir,jump,hook,!hook,aim};
			check(Input(world,self,target,action,fire,guardian,ownerId,rescue),hold,false);
		};
		const auto delta=target?target->GetPos()-pos:vec2(0,-1);
		if(pressure)
		{
			if(!guardian && nearby && CanSwing(world,self,*nearby,nearby->GetPos()-pos,false,ownerId))
			{
				const Action repel{away,0,0,true,nearby->GetPos()-pos};
				check(Input(world,self,nearby,repel,fire,false,ownerId),12,false,true);
			}
			if(!guardian && caster && field.pulls<=1)
				tryMove(0,0,1,caster->GetPos()-pos,12);
			if(rescue && target)tryMove(0,0,1,delta,12);
			// A shallow floor anchor can add thrust without opening a
			// vertical lane to an opponent above or below the fight.
			tryMove(away,0,1,vec2(float(away),0.22f),9);
			tryMove(0,0,0,delta,12);
			tryMove(away,0,0,delta,8);

		}
		if(rescue && target)tryMove(escape,0,1,delta,8);
		if(!pressure || !self.IsGrounded())tryMove(escape,1,0,delta,5);
		tryMove(escape,0,1,vec2(float(escape),-0.18f),8);
		tryMove(0,0,0,delta,4);
		if(!pressure)tryMove(-escape,1,0,delta,5);
		return changed;
	}

	CNetObj_PlayerInput CombatStep(CGameWorld &world,CCharacter &self,CCharacter *target,
		int ownerId,CNetObj_PlayerInput previous,float frame,int task,bool rescue,int threatId,int clearTicks,bool single)
	{
		const int tick=world.GameTick(),id=self.GetCid(),targetId=target?target->GetCid():-1;
		const bool adaptive=g_Config.m_ClAvoidDummyAdaptive;
		const bool busy=frame>(adaptive?0.0185f:0.025f);
		const int power=std::clamp(g_Config.m_ClAvoidDummyPower,0,2);
		const bool guardian=task==dummy_ai::Guardian;
		auto *threat=world.GetCharacterById(threatId);
		const auto velocity=self.Core()->m_Vel;
		vec2 impact{};
		const bool fast=g_Config.m_ClAvoidDummySelfDefense && (length(velocity)>9.f || velocity.y>2.f);
		// Step already swept the current snapshot before any command.
		// A clear longer prefix also clears every shorter query.
		const int riskHorizon=fast?12:6;
		const bool falling=clearTicks<riskHorizon && RiskSoon(world,self,riskHorizon,&impact);
		const bool danger=g_Config.m_ClAvoidDummySelfDefense && (falling ||
			(threat && (threat->Core()->HookedPlayer()==id || distance(threat->GetPos(),self.GetPos())<120.f)));
		const bool returning=!guardian && target && NeedsReturn(*world.Collision(),*target);
		if(!target && !danger && threatId<0 && self.Core()->m_HookState==HOOK_IDLE &&
			std::abs(velocity.x)<0.1f && (std::abs(velocity.y)<0.1f ||
				(self.IsGrounded() && velocity.y>=0.f && velocity.y<=self.Core()->m_Tuning.m_Gravity)) &&
			!RiskSoon(world,self,12))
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
		const bool pursue=!guardian && target && g_Config.m_ClAvoidDummyFreezeIntel;
		if(!pursue || m_Objective.id!=targetId || tick<m_Objective.seen || tick-m_Objective.seen>90)
			m_Objective={};
		vec2 nearest{};
		const float hazard=pursue?FreezeDistance(*world.Collision(),target->GetPos(),&nearest):192.f;
		if(pursue)
		{
			if(hazard<192.f)m_Objective={targetId,tick,nearest};
			else if(m_Objective.id<0 && target->AvoidInput().m_Direction)
			{
				// Look along the escape axis, once per tile interval.
				const int away=-target->AvoidInput().m_Direction;
				if(tick%8==0 || m_LastTarget!=targetId)
					for(int step=6;step<=12;++step)
					{
						const vec2 point=target->GetPos()+vec2(away*32.f*step,0);
						if(!OnFreeze(*world.Collision(),point))continue;
						m_Objective={targetId,tick,point};
						break;
					}
			}
			if(m_Objective.id>=0)
			{
				const float dx=m_Objective.goal.x-target->GetPos().x;
				m_Objective.resisting=std::abs(dx)>24.f && target->AvoidInput().m_Direction*dx<0.f &&
					!world.Collision()->IntersectLine(target->GetPos(),m_Objective.goal,nullptr,nullptr);
			}
		}
		if(combatLearning && m_CombatTick>=0 && m_LastMode==task && tick!=m_ObserveTick && target && targetId==m_ObserveId &&
			tick>=m_ObserveTick && tick-m_ObserveTick<=4)
		{
			const float dist=length(delta);
			// Don't reward dragging a tee out of a strip just because it comes closer.
			const float gain=dummy_ai::Progress(m_ObserveDistance,dist,m_ObserveHazard,hazard);
			m_Learned[m_ObserveId][m_ObservedKind]=dummy_ai::Learn(m_Learned[m_ObserveId][m_ObservedKind],gain);
		}
		if(tick!=m_ObserveTick || targetId!=m_ObserveId)
		{
			m_ObserveTick=tick;m_ObserveId=targetId;
			m_ObserveDistance=length(delta);m_ObserveHazard=hazard;
		}
		if(m_CombatTick<0 || tick<m_CombatTick || tick-m_CombatTick>=interval ||
			(combatLearning && m_CombatTick!=tick &&
				(m_Profiles[targetId].reverse==tick)) ||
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
			const auto seedDeadline=start+(deadline-start)*45/100;
			int horizon=dummy_ai::CombatHorizon(guardian?g_Config.m_ClAvoidDummyHorizon:g_Config.m_ClAvoidDummyCombatHorizon,power,busy,adaptive);
			if(adaptive && !busy)horizon=std::min(horizon,frame>0.013f?32:24);
			const bool pressure=combatLearning && pursue && m_Objective.resisting &&
				m_Profiles[targetId].Persistent() && !falling && power && !busy;
			const int shortH=std::min(horizon,pressure?12:power==0?6:power==2 && !busy && !guardian?12:8);
			const float gap=length(delta);
			if(m_ProgressTarget!=targetId || m_ProgressTick<0 || tick<m_ProgressTick ||
				((!pursue || m_Objective.id<0 || m_BestGap>96.f) && gap<m_BestGap-12.f) || hazard<m_BestHazard-8.f || task!=m_LastMode || rescue!=m_LastRescue)
			{
				m_ProgressTick=tick;
				m_ProgressTarget=targetId;
				m_BestGap=gap;m_BestHazard=hazard;
			}
			const bool stalled=target && (rescue || !guardian) && tick-m_ProgressTick>=20 && g_Config.m_ClAvoidDummyNavigation;
			const bool nav=target&&g_Config.m_ClAvoidDummyNavigation &&
				((stalled && gap>96.f) || world.Collision()->IntersectLine(pos,target->GetPos(),nullptr,nullptr) ||
				(length(delta)>0.01f && TileRisk(*world.Collision(),pos+normalize(delta)*48.f)));
			vec2 waypoint=pos;
			// No search over offensive combos during the safe verification
			// window. Still simulate separation, both landings and any new risk.
			if(guardian && !rescue && target && ((targetId==m_RescueId && m_SafeSince>=0) ||
				(targetId==ownerId && self.Core()->m_HookState==HOOK_IDLE && Lane(world,self,*target).count==0)) &&
				!nav && !falling && threatId<0 && !Frozen(*target) && self.IsGrounded())
			{
				const Action leave{dummy_ai::FollowDirection(delta.x,velocity.x,m_Follow),0,0,false,delta};
				const auto test=Trial(world,id,targetId,ownerId,task,false,leave,10,m_Follow,previous.m_Fire,deadline);
				auto *actor=m_Sim.GetCharacterById(id);
				auto *ally=m_Sim.GetCharacterById(targetId);
				if(test.complete && test.score>-10000.f && actor && ally && !Frozen(*ally) &&
					!RiskSoon(m_Sim,*actor,6) && !RiskSoon(m_Sim,*ally,6))
				{
					m_CombatTick=-1;
					return Input(world,self,target,leave,previous.m_Fire,true,ownerId);
				}
			}
			if(rescue && guardian && !falling && target && threatId<0 && Frozen(*target) &&
				m_Inputs.Delay() && gap<156.f && self.GetActiveWeapon()==WEAPON_HAMMER &&
				g_Config.m_ClAvoidDummyNavigation && !world.Collision()->IntersectLine(pos,target->GetPos(),nullptr,nullptr) &&
				Lane(world,self,*target).count==0)
			{
				CNetObj_PlayerInput help{};
				if(QueuedRescue(world,id,targetId,ownerId,previous.m_Fire,seedDeadline,help))
				{
					m_CombatTick=-1;
					m_Status="RESCUE: queued swing";
					return help;
				}
			}
			// Jump onto a higher ledge before walking under it. Require a
			// clear lane and actual vertical progress in the replay.
			if(rescue && target && !nav && !falling && threatId<0 && self.IsGrounded() &&
				g_Config.m_ClAvoidDummyNavigation && delta.y<-64.f && gap<self.Core()->m_Tuning.m_HookLength &&
				!Lane(world,self,*target).Blocked(pos,target->GetPos()))
			{
				const Action rise{delta.x>4.f?1:delta.x<-4.f?-1:0,1,1,false,delta};
				const auto test=Trial(world,id,targetId,ownerId,task,true,rise,10,m_Follow,previous.m_Fire,deadline);
				auto *actor=m_Sim.GetCharacterById(id);
				if(test.complete && test.score>-10000.f && actor && actor->GetPos().y<pos.y-32.f &&
					distance(actor->GetPos(),target->GetPos())<gap-24.f && !RiskSoon(m_Sim,*actor,5))
				{
					m_CombatTick=-1;
					m_Status="RESCUE: climb";
					return Input(world,self,target,rise,previous.m_Fire,true,ownerId,true);
				}
			}
			// Run and pull together once the hook line clears a corner.
			// A predicted approach must actually attach and reduce separation.
			if(rescue && target && !falling && threatId<0 && Frozen(*target) &&
				g_Config.m_ClAvoidDummyNavigation && gap>64.f && gap<self.Core()->m_Tuning.m_HookLength &&
				!nav && !TileRisk(*world.Collision(),target->GetPos()) && std::abs(delta.y)<112.f &&
				!world.Collision()->IntersectLineTeleHook(pos,target->GetPos(),nullptr,nullptr) &&
				Lane(world,self,*target).count==0)
			{
				const Action pull{delta.x>0?1:-1,0,1,false,delta};
				const auto test=Trial(world,id,targetId,ownerId,task,true,pull,10,m_Follow,previous.m_Fire,deadline);
				auto *actor=m_Sim.GetCharacterById(id);
				auto *ally=m_Sim.GetCharacterById(targetId);
				if(test.complete && test.score>-10000.f && actor && ally &&
					actor->Core()->HookedPlayer()==targetId && distance(actor->GetPos(),ally->GetPos())<gap-12.f &&
					!RiskSoon(m_Sim,*actor,6) && !RiskSoon(m_Sim,*ally,6))
				{
					m_CombatTick=-1;
					m_Status="RESCUE: intercept";
					return Input(world,self,target,pull,previous.m_Fire,true,ownerId,true);
				}
			}
			// A clear, stationary rescue needs no adversarial search. Confirm
			// contact or actual progress in a detached world before committing.
			if(rescue && target && !falling && !nav && threatId<0 && Frozen(*target) &&
				g_Config.m_ClAvoidDummyNavigation && gap<320.f && std::abs(delta.y)<26.f &&
				length(target->Core()->m_Vel)<1.f && !TileRisk(*world.Collision(),target->GetPos()) &&
				Lane(world,self,*target).count==0)
			{
				const bool strike=CanSwing(world,self,*target,delta,true,ownerId);
				const int dir=delta.x>0?1:-1;
				const Action help{strike?0:dir,0,0,strike,delta};
				const auto test=Trial(world,id,targetId,ownerId,task,true,help,10,m_Follow,previous.m_Fire,deadline);
				auto *actor=m_Sim.GetCharacterById(id);
				auto *ally=m_Sim.GetCharacterById(targetId);
				if(test.complete && test.score>-10000.f && actor && ally && !RiskSoon(m_Sim,*actor,5) &&
					(strike?(!Frozen(*ally) && !RiskSoon(m_Sim,*ally,6)):
					(distance(actor->GetPos(),ally->GetPos())<gap-12.f && !stalled)))
				{
					m_CombatTick=-1;
					m_Status=strike?"RESCUE: release":"RESCUE: approach";
					return Input(world,self,target,help,previous.m_Fire,true,ownerId,true);
				}
			}
			// A clear map ray is insufficient when tees are packed together.
			// Cross the lane in the air and strike from a clean angle. Recheck
			// the exit and swing every tick; never hook through a bystander.
			if(rescue && target && !falling && g_Config.m_ClAvoidDummyNavigation && gap<240.f &&
				!world.Collision()->IntersectLine(pos,target->GetPos(),nullptr,nullptr))
			{
				const Lane lane(world,self,*target);
				vec2 ray=delta;
				const bool blocked=lane.Blocked(pos,target->GetPos(),32.f);
				const auto v=self.Core()->m_Vel;
				if(gap<=64.f && RescueAim(world,self,*target,ray,ownerId))
				{
					const Action hit{v.x>1.f?-1:v.x<-1.f?1:0,0,0,true,ray};
					auto test=Trial(world,id,targetId,ownerId,task,true,hit,8,m_Follow,previous.m_Fire,deadline);
					if(test.complete && test.score>-10000.f)
					{
						m_CombatTick=-1;
						m_Status="RESCUE: clear swing";
						return Input(world,self,target,hit,previous.m_Fire,true,ownerId,true);
					}
				}
				if((blocked || (lane.count && stalled && gap<64.f)) && std::abs(delta.y)<58.f &&
					!world.Collision()->TestBox(pos-vec2(0,54),CCharacterCore::PhysicalSizeVec2()))
				{
					const int dir=delta.x>0?1:-1;
					const bool jump=!(self.Core()->m_Jumped&1) && v.y>=-1.f;
					const Action cross{dir,jump,0,false,vec2(dir,-1)};
					const auto test=Trial(world,id,targetId,ownerId,task,true,cross,12,m_Follow,previous.m_Fire,deadline);
					if(test.complete && test.score>-10000.f)
					{
						m_CombatTick=-1;
						m_Status="RESCUE: crossing";
						return Input(world,self,target,cross,previous.m_Fire,true,ownerId,true);
					}
				}
			}
			const bool obstructed=nav && rescue && world.Collision()->IntersectLine(pos,target->GetPos(),nullptr,nullptr);
			// Keep the line through the opening while lifting a victim. A
			// jump here would bring the platform between the hook and ally.
			if(rescue && !obstructed && !falling && g_Config.m_ClAvoidDummyNavigation &&
				delta.y>48.f && gap<self.Core()->m_Tuning.m_HookLength &&
				(OnFreeze(*world.Collision(),target->GetPos()) || self.Core()->HookedPlayer()==targetId) &&
				!world.Collision()->IntersectLineTeleHook(pos,target->GetPos(),nullptr,nullptr) &&
				!Lane(world,self,*target).Blocked(pos,target->GetPos()))
			{
				const int stopX=velocity.x>1.f?-1:velocity.x<-1.f?1:0;
				const Action lift{stopX,0,1,false,delta};
				const auto test=Trial(world,id,targetId,ownerId,task,true,lift,10,m_Follow,previous.m_Fire,deadline);
				auto *actor=m_Sim.GetCharacterById(id);
				auto *ally=m_Sim.GetCharacterById(targetId);
				if(test.complete && test.score>-10000.f && actor && ally && actor->Core()->HookedPlayer()==targetId &&
					ally->GetPos().y<target->GetPos().y-4.f && !RiskSoon(m_Sim,*actor,5))
				{
					m_CombatTick=-1;
					m_Status="RESCUE: lift";
					return Input(world,self,target,lift,previous.m_Fire,true,ownerId,true);
				}
			}
			// A clear center ray immediately after a turn can still send a hook
			// into the lip of a platform. Close on foot while a short, safe
			// replay keeps making progress toward a stationary ally.
			if(g_Config.m_ClAvoidDummyNavigation && !obstructed && rescue && !falling && m_Detour.target==targetId &&
				tick>=m_Detour.last && tick-m_Detour.last<=2 && std::abs(delta.x)>70.f &&
				std::abs(delta.y)<100.f && length(target->Core()->m_Vel)<1.f &&
				!TileRisk(*world.Collision(),target->GetPos()) && tick-m_Detour.since<16)
			{
				Action run{delta.x>0?1:-1,0,0,false,delta};
				const auto test=Trial(world,id,targetId,ownerId,task,true,run,10,m_Follow,previous.m_Fire,deadline);
				auto *actor=m_Sim.GetCharacterById(id);
				if(test.complete && test.score>-10000.f && actor && distance(actor->GetPos(),target->GetPos())<gap-12.f)
				{
					m_Detour.last=tick;
					if(distance(pos,m_Detour.origin)>12.f){m_Detour.origin=pos;m_Detour.since=tick;}
					m_CombatTick=-1;
					m_Status="RESCUE: closing";
					return Input(world,self,target,run,previous.m_Fire,true,ownerId,true);
				}
			}
			if(obstructed && !falling)
			{
				const Lane lane(world,self,*target);
				auto &route=m_Detour;
				const auto goal=target->GetPos();
				if(route.target!=targetId || tick<route.last || tick-route.last>2 || distance(goal,route.goal)>24.f)
					route={targetId,tick,tick,-1,pos,goal};
				route.last=tick;
				// Judge progress by actual movement, including moving away
				// from the ally. Retry a different opening after a stall.
				if(distance(pos,route.origin)>12.f){route.origin=pos;route.since=tick;route.avoidStep=vec2(0,0);route.alternate=false;}
				if(!route.interrupted && tick-route.since>=16)
				{
					route.alternate=!route.alternate;
					route.avoidStep=vec2(0,0);
					if(route.alternate && !route.waiting)
					{
						const vec2 failed=route.corner-pos;
						route.avoidStep=std::abs(failed.x)>std::abs(failed.y)?vec2(failed.x,0):vec2(0,failed.y);
					}
					route.since=tick;
					route.search=-1;
				}
				if(route.interrupted || route.search<0 || distance(route.goal,goal)>8.f || tick-route.search>=(route.waiting?6:2) ||
					(!route.waiting && distance(route.corner,pos)<18.f))
				{
					route.interrupted=false;
					route.corner=RescueCorner(*world.Collision(),pos,goal,route.avoidStep,start+(deadline-start)/3,lane,self.Core()->m_Tuning.m_HookLength,route.interrupted);
					if(route.interrupted)route.since=tick;
					route.search=tick;
					route.waiting=route.corner==pos;
					route.goal=goal;
				}
				const auto corner=route.waiting?pos:route.corner;
				const auto v=self.Core()->m_Vel;
				const int brake=v.x>1.f?-1:v.x<-1.f?1:0;
				if(((!route.waiting && (route.alternate || goal.y<pos.y-128.f)) ||
					(route.waiting && route.alternate && !route.interrupted && route.search==tick)) && Clock::now()<deadline)
				{
					CNetObj_PlayerInput movement{};
					if(Traverse(world,self,goal,ownerId,previous.m_Fire,deadline,movement))
					{
						m_CombatTick=-1;
						m_Status="RESCUE: traverse";
						return movement;
					}
				}
				if(corner==pos && length(v)<1.f && !RiskSoon(world,self,12))
				{
					m_CombatTick=-1;
					m_Status="RESCUE: waiting";
					return Input(world,self,nullptr,Action{},previous.m_Fire,true,ownerId);
				}
				const auto offset=corner-pos;
				const int dir=offset.x>3.f?1:offset.x<-3.f?-1:0;
				// Take off before reaching a wall. Below a shelf, stop
				// horizontally before the trailing edge hits the underside.
				const bool higher=delta.y<-56.f;
				const bool wallAhead=!higher && std::abs(delta.y)<32.f && dir &&
					world.Collision()->CheckPoint(pos+vec2(dir*76.f,0)) &&
					!world.Collision()->CheckPoint(pos+vec2(dir*76.f,-160.f));
				const bool clearAbove=higher && !world.Collision()->IntersectLine(pos,vec2(pos.x,goal.y),nullptr,nullptr);
				const bool climb=offset.y<-20.f || wallAhead || (clearAbove && std::abs(delta.x)<168.f && self.IsGrounded());
				const bool jump=climb && !(self.Core()->m_Jumped&1) && v.y>=-1.f;
				const bool drop=offset.y>20.f;
				// The center can cross a lip while the trailing half of the tee
				// is still supported. Clear the full footprint before braking.
				const bool onLip=drop && self.IsGrounded() &&
					!world.Collision()->TestBox(vec2(corner.x,pos.y+24.f),CCharacterCore::PhysicalSizeVec2());
				int move=onLip && std::abs(offset.x)>1.f?(offset.x>0?1:-1):
					route.waiting || (drop && std::abs(offset.x)<4.f)?brake:dir;
				if(higher && !route.waiting && clearAbove)
				{
					const float ahead=v.x*(1.f+std::abs(v.x)/(2.f*std::max(0.1f,float(self.Core()->m_Tuning.m_AirControlAccel))));
					const vec2 at=pos+vec2(ahead+(delta.x>0?23.f:-23.f),0.f);
					if(world.Collision()->IntersectLine(at,vec2(at.x,goal.y),nullptr,nullptr))move=brake;
				}
				// Validate the detour independently of distance to the ally.
				// Old hook and attack plans cannot steer into the obstruction.
				const vec2 aim=route.waiting?vec2(0,-1):offset;
				for(Action a:{Action{move,jump,0,false,aim},Action{brake,0,0,false,vec2(0,-1)}})
				{
					const auto test=Trial(world,id,targetId,ownerId,task,true,a,10,m_Follow,previous.m_Fire,deadline);
					if(!test.complete)break;
					if(test.score<=-10000.f)continue;
					// When the first leg cannot move us, try a verified jump
					// and release before waiting for a geometric re-route.
					if(route.alternate && !route.waiting && a.dir && self.IsGrounded())
					{
						auto *future=m_Sim.GetCharacterById(id);
						if(future && distance(pos,future->GetPos())<4.f)
						{
							const Action takeoff{a.dir,1,0,false,aim};
							const CombatPlan vault{takeoff,{a.dir,0,0,false,aim},1,3};
							const auto probe=Trial(world,id,targetId,ownerId,task,true,takeoff,12,m_Follow,previous.m_Fire,deadline,&vault);
							auto *endActor=m_Sim.GetCharacterById(id);
							if(probe.complete && probe.score>-10000.f && endActor &&
								distance(endActor->GetPos(),corner)<distance(pos,corner) && !RiskSoon(m_Sim,*endActor,5))
								a=takeoff;
						}
					}
					m_CombatTick=-1;
					m_Status="RESCUE: detour";
					return Input(world,self,target,a,previous.m_Fire,true,ownerId,true);
				}
				// No verified approach. Release the interaction instead of
				// falling back to a direct hook into the obstruction.
				m_CombatTick=-1;
				m_Status="RESCUE: waiting";
				return Input(world,self,nullptr,Action{},previous.m_Fire,true,ownerId);
			}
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
			if(target)
				for(int i=0;i<3;++i)
					lead=delta+target->Core()->m_Vel*std::clamp((length(lead)-42.f)/hookSpeed,0.f,10.f);
			std::array<CombatPlan,80> candidates{};
			int n=0;
			auto add=[&](Action a,int kind,Action b=Action{},int split=101)
			{
				auto same=[](const Action &x,const Action &y){
					return x.dir==y.dir && x.jump==y.jump && x.hook==y.hook && x.swing==y.swing && x.brakePull==y.brakePull &&
						(!(x.hook || x.swing) || x.aim==y.aim);
				};
				for(int i=0;i<n;++i)
				{
					const auto &old=candidates[i];
					if(old.starts[0]==101 && old.split==split && same(old.first,a) && (split==101 || same(old.second,b)))return;
				}
				if(n<(int)candidates.size())candidates[n++]={a,b,split,kind};
			};
			const Action stop{0,0,0,false,lead};
			const bool attack=target && !guardian;
			const bool edge=attack && gap>1.f && TileRisk(*world.Collision(),pos+normalize(delta)*40.f);
			const int advance=edge?brake:desired;
			const bool contact=attack && CanSwing(world,self,*target,delta,false,ownerId);
			bool exposed=false;
			if(threat && !falling && g_Config.m_ClAvoidDummySelfDefense && g_Config.m_ClAvoidDummyCounter)
			{
				const auto risk=Vulnerability(world,self,*threat);
				if(risk.ticks && risk.pull)
				{
					// Keep counter-pressure across the strip while creating room
					// to decelerate. Avoid pulling an ally into the trajectory.
					const bool contest=attack && threat==target;
					const Action resist{risk.away,0,contest,contest,contest?lead:vec2(0,-1)};
					add(resist,1,{brake,0,0,contest,delta},std::clamp(risk.ticks/2,1,5));
					add({risk.away,0,0,contest,delta},0);
				}
				if(risk.ticks && risk.ceiling && self.IsGrounded() && attack && target==threat)
				{
					// Prefer a grounded hammer exchange. Rank the original
					// choices under a real counter instead of forcing a swing.
					// On a slow frame, replaying Counter during both seed
					// ranking and verification starves the latter. Verify it once.
					exposed=!busy;
				}
			}
			if(falling && fast && velocity.y<-4.f && impact.y<pos.y-10.f &&
				g_Config.m_ClAvoidDummySelfDefense)
			{
				// Brake upward flight against a hookable floor. Releasing a
				// stale attachment costs one tick in the actual replay.
				const auto *k=self.Core();
				const bool release=k->m_HookState!=HOOK_IDLE &&
					!(k->m_HookState==HOOK_GRABBED && k->HookedPlayer()<0 && k->m_HookPos.y>pos.y);
				for(float x:{0.f,-0.6f,0.6f})
				{
					const vec2 ray=normalize(vec2(x,1));
					if(world.Collision()->IntersectLineTeleHook(pos+ray*42.f,pos+ray*float(k->m_Tuning.m_HookLength),
						nullptr,nullptr)!=TILE_SOLID)continue;
					const Action arrest{brake,0,1,false,ray};
					const CombatPlan plan{release?stop:arrest,arrest,1,0};
					const auto test=Trial(world,id,targetId,ownerId,task,rescue,plan.first,12,m_Follow,
						previous.m_Fire,seedDeadline,&plan);
					if(!test.complete)break;
					auto *actor=m_Sim.GetCharacterById(id);
					if(test.score<=-10000.f || !actor || RiskSoon(m_Sim,*actor,5))continue;
					m_CombatTick=-1;
					m_Status="DEFEND: ceiling";
					return Input(world,self,target,plan.first,previous.m_Fire,guardian,ownerId,rescue);
				}
			}
			// Air control alone cannot cancel a close hammer impulse. Keep a
			// braking margin while facing a nearby enemy with a hazard behind us.
			if(g_Config.m_ClAvoidDummySelfDefense && !falling && !rescue && !self.IsGrounded() &&
				std::abs(velocity.x)<5.f && (guardian || (threat && distance(pos,threat->GetPos())<100.f &&
					std::abs(threat->GetPos().y-pos.y)<40.f && threat->AvoidHammerReady())))
			{
				auto &map=*world.Collision();
				for(int dir:{-1,1})
				{
					if(!guardian && (threat->GetPos().x-pos.x)*dir<0.f)continue;
					const vec2 back=pos-vec2(dir*80.f,0.f);
					if((!TileRisk(map,back) && !TileRisk(map,pos-vec2(dir*40.f,0.f))) ||
						map.IntersectLine(pos,back,nullptr,nullptr))continue;
					const Action cover{dir,0,0,false,delta};
					const auto test=Trial(world,id,targetId,ownerId,task,false,cover,8,m_Follow,previous.m_Fire,deadline);
					if(!test.complete || test.score<=-10000.f)continue;
					m_CombatTick=-1;
					m_Status="DEFEND: margin";
					return Input(world,self,target,cover,previous.m_Fire,guardian,ownerId);
				}
			}
			if(falling && fast && std::abs(velocity.x)>9.f && (impact.x-pos.x)*velocity.x>0.f)
			{
				// A held player or a flying hook cannot be redirected by changing aim.
				// Replay the release tick and test off-axis anchors around intervening tees.
				const float reach=self.Core()->m_Tuning.m_HookLength;
				const auto *core=self.Core();
				const bool tether=core->m_HookState==HOOK_GRABBED && core->HookedPlayer()<0 &&
					(core->m_HookPos.x-pos.x)*brake>0.f;
				const bool flying=core->m_HookState==HOOK_FLYING && core->m_HookDir.x*brake>0.f;
				const bool release=core->m_HookState!=HOOK_IDLE;
				if(flying || tether)
				{
					const Action hold{brake,0,1,false,vec2(float(brake),0.f),true};
					const auto test=Trial(world,id,targetId,ownerId,task,rescue,hold,12,m_Follow,previous.m_Fire,deadline);
					if(test.complete && test.score>-10000.f)
					{
						m_CombatTick=-1;
						m_Status="DEFEND: anchor";
						return Input(world,self,target,hold,previous.m_Fire,guardian,ownerId,rescue);
					}
				}
				for(float slope:{0.f,-0.65f,0.65f,-1.2f,1.2f})
				{
					const vec2 aim=normalize(vec2(float(brake),slope));
					vec2 hit;
					if(world.Collision()->IntersectLineTeleHook(pos+aim*42.f,pos+aim*reach,&hit,nullptr)!=TILE_SOLID)continue;
					const Action arrest{brake,0,1,false,aim,true};
					const Action drop{brake,0,0,false,aim};
					const CombatPlan plan{release?drop:arrest,arrest,1,0};
					const auto test=Trial(world,id,targetId,ownerId,task,rescue,plan.first,12,m_Follow,previous.m_Fire,deadline,&plan);
					if(!test.complete)break;
					if(test.score<=-10000.f)continue;
					m_CombatTick=-1;
					m_Status="DEFEND: brake";
					return Input(world,self,target,plan.first,previous.m_Fire,guardian,ownerId,rescue);
				}
			}
			if(falling && g_Config.m_ClAvoidDummySelfDefense)
			{
				// A lateral impulse can outlast the remaining air control.
				// Test an anchor opposing the actual momentum before pursuit.
				const vec2 v=self.Core()->m_Vel;
				// Don't brake over a pit when momentum carries us to a safe bank.
				// Propose a landing on solid ground, then validate it like every other seed.
				if(v.y>0.f && impact.y>pos.y+12.f)
				{
					auto &map=*world.Collision();
					float bestLanding=1e9f;
					int steer=0;
					for(int dx=-5;dx<=5;++dx)
					for(int dy=-2;dy<=0;++dy)
					{
						const vec2 ground=impact+vec2(dx*32.f,dy*32.f);
						if(!map.CheckPoint(ground))continue;
						const vec2 land=map.GetPos(map.GetPureMapIndex(ground))-vec2(0,32);
						if(TileRisk(map,land) || map.TestBox(land,CCharacterCore::PhysicalSizeVec2()))continue;
						const float cost=distance(land,pos+v*4.f);
						if(cost<bestLanding){bestLanding=cost;steer=land.x>pos.x?1:-1;}
					}
					if(steer)
					{
						add({steer,0,0,false,delta},0);
						add({steer,1,0,false,delta},0);
						add({steer,1,1,false,vec2(steer*0.75f,-1.f)},0);
					}
				}
				if(std::abs(v.x)>4.f)
					add({brake,0,1,false,vec2(float(brake),0.f)},0);
				add({brake,0,0,false,vec2(0,-1)},0);
				add({brake,1,1,false,vec2(0,-1)},0);
			}
			if(attack && falling)add({brake,1,0,false,delta},0);
			if(attack && returning && pursue && target->m_FreezeTime>0 && target->m_FreezeTime<=8 &&
				!target->Core()->m_LiveFrozen && !OnFreeze(*world.Collision(),target->GetPos()) &&
				(target->AvoidInput().m_Direction || target->AvoidInput().m_Jump) && !falling && !nav)
			{
				const vec2 exit=AfterThaw(*world.Collision(),*target,10)-pos;
				const int intercept=exit.x>4.f?1:exit.x<-4.f?-1:0;
				add({intercept,0,0,false,exit},4,{intercept,exit.y<-32.f,0,true,delta},std::max(1,target->m_FreezeTime-1));
			}
			if(guardian && target && !danger)
			{
				if(rescue)
				{
					if(CanSwing(world,self,*target,delta,true,ownerId))add({brake,0,0,true,delta},2);
					add({-toward,0,1,true,lead},1);
				}
				else add({desired,0,0,false,route},3);
			}
			// Crossing to the shove side and pulling from the strip side
			// are different plans. Give a pull-and-release a chance before
			// close-range swings exhaust the seed window.
			vec2 strip=target?target->GetPos():pos;
			const bool located=attack && !nav && g_Config.m_ClAvoidDummyFreezeIntel &&
				FreezeDistance(*world.Collision(),target->GetPos(),&strip)<192.f;
			const vec2 drive=located?strip-target->GetPos():vec2(0,0);
			// Keep the normal follow-up bookkeeping even for a short verified
			// action. Re-evaluate the next tick as the contact geometry changes.
			auto commit=[&](const Action &move,int kind,const char *status){
				m_Combat={move,{},101,kind};
				m_CombatTick=tick;m_CombatPower=-1;
				m_LastTarget=targetId;m_LastMode=task;m_LastRescue=rescue;
				m_LastThreat=threatId;m_LastDanger=danger;m_ObservedKind=kind;
				m_Status=status;
				auto out=Input(world,self,target,move,previous.m_Fire,false,ownerId);
				if(out.m_Fire!=previous.m_Fire)m_LastFireTick=tick;
				return out;
			};
			if(attack && pursue && !falling && !returning && !danger && !nav && single && !Frozen(*target) &&
				!busy && power && g_Config.m_ClAvoidDummyCombo && g_Config.m_ClAvoidDummyCombatPredict)
			{
				Action step;
				if(Reel(world,self,*target,ownerId,previous.m_Fire,seedDeadline,step))
					return commit(step,1,step.hook?"ATTACK: reel":"ATTACK: drop");
			}
			// Distinct closing and disengagement schedules for an opponent
			// who can hit back. Keep the existing safety seeds ahead of them.
			if(attack && !falling && !nav && !returning && gap>1.f && gap<175.f &&
				g_Config.m_ClAvoidDummyCombo && threatId==targetId &&
				(HammerPressure(world,*target) || target->Core()->HookedPlayer()==id))
			{
				const int side=delta.x>0.f?1:-1;
				const float closing=dot(velocity-target->Core()->m_Vel,delta/gap);
				const float accel=std::max(.1f,float(self.Core()->m_Tuning.m_GroundControlAccel));
				const float reach=self.GetProximityRadius()*2.f;
				const float runway=std::max(0.f,gap-reach);
				const int eta=std::clamp(int(std::ceil((std::sqrt(closing*closing+2*accel*runway)-closing)/accel)),1,9);
				const Action intercept{side,0,0,true,delta};
				const Action release{brake,0,0,true,delta};
				const Action reel{-side,0,1,false,lead,true};
				if(m_Policy&Reach)
				{
					// Hit on entry and release before our own inertia takes us
					// past the opponent. A short hook can instead close a gap.
					add(intercept,2,release,eta);
					if(!contact && !edge)add({side,0,1,false,lead},4,intercept,
						std::clamp(int((gap-42.f)/hookSpeed)+1,1,eta));
				}
				if((m_Policy&Feint) && !edge)
				{
					// Cross the strike line after their swing, or step back
					// before pulling. The simulation owns the final ranking.
					add({-side,0,0,contact,delta},4,intercept,std::clamp(eta,2,5));
					if(located && drive.x*side<0.f)add(reel,1,release,eta+1);
				}
			}
			// A timer on dry ground can be converted without a swing.
			// Walk into a resting tee, release before it reaches the edge.
			if(returning && pursue && !falling && threatId<0 && target->m_FreezeTime>0 &&
				located && !nav && self.IsGrounded() && target->IsGrounded() &&
				drive.x*delta.x>0.f && std::abs(drive.y)<16.f && std::abs(delta.y)<10.f &&
				std::abs(drive.x)<96.f && gap<90.f && !OnFreeze(*world.Collision(),target->GetPos()))
			{
				const int side=delta.x>0?1:-1;
				const float remaining=std::abs(drive.x);
				const float speed=std::max(0.f,side*velocity.x);
				const int dir=remaining>speed*2.f+8.f?side:brake;
				const Action walk{dir,0,0,false,delta};
				const CombatPlan push{walk,stop,2,3};
				auto test=Trial(world,id,targetId,ownerId,task,false,walk,9,m_Follow,
					previous.m_Fire,deadline,&push,Observed,{},false,-1,false,true);
				if(test.complete && test.score>-10000.f)return commit(walk,3,"ATTACK: body push");
			}
			// A shallow floor strip has no vertical backstop. Compare
			// coasting with brief catches on the descent, then stay clear
			// of the landing instead of swinging the tee out of the pit.
			if(attack && pursue && !falling && !nav && located && !returning && g_Config.m_ClAvoidDummyCombo &&
				(threatId<0 || threatId==targetId) && self.IsGrounded() &&
				!target->IsGrounded() && target->Core()->m_Vel.y>=-3.f &&
				std::abs(strip.y-pos.y)<20.f && !OnFreeze(*world.Collision(),strip-vec2(0,32)) &&
				world.Collision()->CheckPoint(strip+vec2(0,32)) && !HammerPressure(world,*target))
			{
				const Action coast{brake,0,0,false,delta};
				const Action catchAir{brake,0,1,false,lead,true};
				const auto until=std::min(deadline,start+(deadline-start)/2);
				for(int duration:{0,2,5,9,13})
				{
					if(Clock::now()>=until)break;
					const CombatPlan drop{duration?catchAir:coast,stop,duration?duration:1,1};
					const auto test=Trial(world,id,targetId,ownerId,task,false,drop.first,std::min(horizon,28),
						m_Follow,previous.m_Fire,until,&drop,Observed,{},false,-1,true);
					if(!test.complete)break;
					if(test.settled)return commit(drop.first,1,"ATTACK: floor drop");
				}
			}
			// A timer is not a permanent win. Under overhead freeze, keep
			// a low interception lane until a second strike can actually
			// return the victim. Do not follow a falling opponent upward.
			if(returning && pursue && !falling && threatId<0 && target->m_FreezeTime>8 &&
				!world.Collision()->IntersectLine(pos,target->GetPos(),nullptr,nullptr) &&
				!target->Core()->m_DeepFrozen && !target->Core()->m_LiveFrozen &&
				!OnFreeze(*world.Collision(),target->GetPos()) && gap<240.f)
			{
				vec2 point;
				if(FreezeDistance(*world.Collision(),target->GetPos(),&point)<160.f &&
					point.y<target->GetPos().y-16.f && std::abs(point.x-target->GetPos().x)<32.f)
				{
					const float offset=delta.x+3.f*(target->Core()->m_Vel.x-velocity.x);
					const int steer=offset>18.f?1:offset<-18.f?-1:brake;
					const Action cover{steer,0,0,false,delta};
					const int depth=std::min(horizon,10);
					const CombatPlan guard{cover,stop,3,3};
					const auto test=Trial(world,id,targetId,ownerId,task,false,cover,depth,m_Follow,
						previous.m_Fire,seedDeadline,&guard);
					auto *actor=m_Sim.GetCharacterById(id);
					if(test.complete && test.score>-10000.f && actor && !RiskSoon(m_Sim,*actor,6))
					{
						if(contact && delta.y<-10.f)
						{
							const Action tap{brake,0,0,true,delta};
							const CombatPlan shot{tap,cover,1,2};
							const auto result=Trial(world,id,targetId,ownerId,task,false,tap,depth,m_Follow,
								previous.m_Fire,seedDeadline,&shot);
							auto *peer=m_Sim.GetCharacterById(targetId);
							if(result.complete && result.score>-10000.f && peer && Frozen(*peer) &&
								OnFreeze(*world.Collision(),peer->GetPos()) && !NeedsReturn(*world.Collision(),*peer))
								return commit(tap,2,"ATTACK: return");
						}
						return commit(cover,3,"ATTACK: screen");
					}
				}
			}
			const bool quiet=combatLearning && pursue && !falling && !nav && gap<300.f &&
				g_Config.m_ClAvoidDummyCombo && !target->AvoidInput().m_Direction &&
				!target->AvoidInput().m_Hook && !target->AvoidInput().m_Jump &&
				m_Profiles[targetId].hook<0.01f && m_Profiles[targetId].lastJump<0 && !stalled &&
				!HammerPressure(world,*target) && (threatId<0 || threatId==targetId);
			// Across a drop, pull from solid ground instead of jumping over
			// the opponent. Validate the release on the actual map.
			if(quiet && located && drive.y>12.f && drive.x*delta.x<=0.f && self.IsGrounded() &&
				!returning && gap>36.f && std::abs(delta.y)<62.f)
			{
				const int back=gap<110.f && std::abs(strip.x-pos.x)<72.f ? (delta.x>0?-1:1):0;
				const Action pull{back,0,1,false,lead,true};
				const int depth=std::min(16,horizon);
				const auto limit=start+(deadline-start)/3;
				for(int duration:{0,depth})
				{
					const CombatPlan drop{duration?pull:stop,{},101,1};
					const auto test=Trial(world,id,targetId,ownerId,task,false,drop.first,
						depth,m_Follow,previous.m_Fire,limit,&drop,Observed,{},false,-1,true);
					if(!test.complete)break;
					auto *peer=m_Sim.GetCharacterById(targetId);
					auto *actor=m_Sim.GetCharacterById(id);
					if(test.score<=-10000.f || !peer || !actor || RiskSoon(m_Sim,*actor,6))continue;
					const auto dest=peer->GetPos();
					if(test.settled || (Frozen(*peer) && OnFreeze(*world.Collision(),dest)) ||
						(duration && actor->Core()->HookedPlayer()==targetId &&
						distance(dest,strip)<hazard-6.f))
						return commit(drop.first,1,"ATTACK: drop");
				}
			}
			const int pushSide=delta.x>0?1:-1;
			bool laneAhead=located && drive.x*pushSide>16.f && std::abs(drive.y)<=16.f;
			if(quiet && !located)
				for(int tile=6;tile<=9 && !laneAhead;++tile)
					laneAhead=OnFreeze(*world.Collision(),target->GetPos()+vec2(pushSide*tile*32.f,0));
			// A coasting opponent may pass through the strip before the next
			// search. Compare releasing now with short braking pulls. Accept
			// only completed trajectories with a safe exit for the attacker.
			if(quiet && m_Profiles[targetId].groundLane && !busy && power && located && hazard<96.f && std::abs(drive.y)<=16.f &&
				(returning || (dot(drive,target->Core()->m_Vel)>0.f && hazard<length(target->Core()->m_Vel)*12.f+16.f)))
			{
				const int depth=std::min(horizon,16);
				const auto limit=start+(deadline-start)/4;
				for(int duration:{0,1,2,3,5,8,12,4,6,10,14})
				{
					if(duration>=depth || Clock::now()>=limit)break;
					const Action pull{0,0,1,false,lead,true};
					const CombatPlan finish{duration?pull:stop,stop,duration?duration:101,1};
					const auto test=Trial(world,id,targetId,ownerId,task,false,finish.first,
						depth,m_Follow,previous.m_Fire,limit,&finish,Observed,{},false,-1,true);
					if(!test.complete)break;
					if(!test.settled)continue;
					return commit(finish.first,1,"ATTACK: settle");
				}
			}
			// Match the speed of a passive tee from behind. Delay takeoff
			// until the first impulse has lifted it into a second striking lane.
			if(quiet && m_Profiles[targetId].groundLane && !returning && laneAhead && std::abs(delta.x)>10.f && gap<260.f)
			{
				const int side=delta.x>0?1:-1;
				const auto v=target->Core()->m_Vel;
				const float offset=std::abs(delta.x)-41.f;
				const float needed=side*v.x+offset*0.32f;
				const int walk=side*velocity.x<needed-1.f?side:side*velocity.x>needed+1.f?-side:0;
				const bool airborne=!target->IsGrounded();
				const bool chase=!located || std::abs(drive.x)>std::max(18.f,side*v.x*13.f);
				const bool jump=chase && airborne && self.IsGrounded() && delta.y<-42.f && self.AvoidReload()<=7;
				const bool swing=chase && contact && delta.y>-18.f && delta.y<36.f && side*velocity.x>=-1.f;
				const Action press{walk,jump,0,swing,delta};
				const CombatPlan approach{press,stop,1,2};
				const auto test=Trial(world,id,targetId,ownerId,task,false,press,10,m_Follow,previous.m_Fire,deadline,&approach);
				auto *actor=m_Sim.GetCharacterById(id);
				if(test.complete && test.score>-10000.f && actor && !RiskSoon(m_Sim,*actor,5))
					return commit(press,2,"ATTACK: follow");
			}
			// A runner pushing against us can reverse the previous knockback
			// before reload. Stay between them and the escape lane. Do not
			// jump away from a grounded block just to reduce short-term gap.
			if(pressure && !nav && !returning && !falling && !HammerPressure(world,*target) &&
				g_Config.m_ClAvoidDummyCombo && !target->AvoidInput().m_Hook)
			{
				const int side=m_Objective.goal.x>target->GetPos().x?1:-1;
				if(delta.x*side>0.f && gap<140.f && std::abs(delta.y)<72.f)
				{
					const bool rise=delta.y<-30.f && self.IsGrounded() && target->Core()->m_Vel.y<-2.f;
					const Action block{side,rise,0,contact && delta.y>-20.f,delta};
					const CombatPlan press{block,{side,0,0,true,delta},1,2};
					const auto test=Trial(world,id,targetId,ownerId,task,false,block,10,m_Follow,
						previous.m_Fire,seedDeadline,&press,Observed);
					auto *actor=m_Sim.GetCharacterById(id);
					auto *runner=m_Sim.GetCharacterById(targetId);
					if(test.complete && test.score>-10000.f && actor && runner && !RiskSoon(m_Sim,*actor,5) &&
						(runner->GetPos().x-target->GetPos().x)*side>6.f &&
						(runner->GetPos().x-actor->GetPos().x)*side>0.f)
						return commit(block,2,"ATTACK: contain");
				}
			}
			if(pressure && !nav && !returning && g_Config.m_ClAvoidDummyCombo)
			{
				const int side=m_Objective.goal.x>target->GetPos().x?1:-1;
				if(delta.x*side>0.f)
				{
					const float closing=std::max(4.f,side*(velocity.x-target->Core()->m_Vel.x));
					const int meet=std::clamp(int((std::abs(delta.x)-28.f)/closing)+2,1,9);
					const Action pin{side,0,0,false,delta};
					const Action hit{side,0,0,true,delta};
					const Action rise{side,1,0,true,delta};
					add(hit,2);
					add(pin,3,hit,meet);
					add(hit,4,rise,2);
					add(rise,4,hit,2);
					if(stalled || gap>80.f)
					{
						// Look for a reachable floor or ceiling anchor for a
						// speed boost. Drop the hook before contact.
						for(float slope:{0.14f,-0.6f})
						{
							const vec2 ray=normalize(vec2(float(side),slope));
							vec2 anchor;
							if(world.Collision()->IntersectLineTeleHook(pos+ray*42.f,
								pos+ray*float(self.Core()->m_Tuning.m_HookLength),&anchor,nullptr)!=TILE_SOLID ||
								distance(pos,anchor)<48.f)continue;
							add({side,0,1,false,ray},4,hit,std::min(meet,3));
						}
					}
				}
			}
			const bool front=located && dot(drive,delta)<0.f && std::abs(drive.x)>12.f;
			if(attack && m_Objective.resisting && !falling && !nav && !returning)
			{
				const int side=m_Objective.goal.x>target->GetPos().x?1:-1;
				if(delta.x*side<0.f)
				{
					// Keep tension from the leading side, then release before
					// the strip. Approaching the runner would cancel the pull.
					const int run=(m_Objective.goal.x-pos.x)*side>52.f?side:brake;
					add({run,0,1,false,lead},1);
					add({run,1,1,false,lead},1);
				}
				else if(contact)add({brake,0,0,true,delta},2);
			}
			// A recently striking opponent can punish a stationary close pull.
			// Let a charging tee run underneath, or hit from the safe side and
			// keep moving through its reload window. Score with normal rollouts.
			if(attack && !falling && !returning && !nav && threatId==targetId &&
				HammerPressure(world,*target) && gap<120.f)
			{
				const int side=delta.x>0.f?1:-1;
				if(g_Config.m_ClAvoidDummyCombo && target->AvoidInput().m_Hook)
				{
					// Break a clinch with a short lateral step before swinging.
					for(int dir:{-side,side})
					{
						add({dir,0,0,false,delta},4,{0,0,0,true,delta},3);
						add({dir,0,0,true,delta},4,{-dir,0,0,true,delta},4);
					}
				}
				if(front)
				{
					add({side,1,0,false,delta},3);
					add({0,1,0,false,delta},3);
					if(g_Config.m_ClAvoidDummyCombo)
						add({side,1,0,false,delta},4,{-side,0,1,true,lead},4);
				}
				else
				{
					add({side,0,0,true,delta},2);
					add({side,0,1,true,lead},1);
					if(g_Config.m_ClAvoidDummyCombo)
						add({side,0,0,true,delta},4,{side,0,1,false,lead},2);
				}
			}
			if(front && !falling && !returning)
			{
				const int side=drive.x>0?1:-1;
				const float margin=(strip.x-pos.x)*side;
				const int pull=margin>36.f+std::max(0.f,velocity.x*side)*3.f?side:brake;
				const int flight=std::clamp(int(gap/hookSpeed)+1,1,6);
				const float closing=std::max(0.f,target->Core()->m_Vel.x*side);
				const int release=std::clamp(int((std::abs(drive.x)-16.f)/(closing+5.f)),flight,9);
				add({pull,0,1,false,lead},1,{brake,0,0,false,delta},release);
				if(stalled && g_Config.m_ClAvoidDummyCombo)
					add({toward,1,0,false,delta},4,{side,0,0,true,delta},std::clamp(int(gap/9.f),2,8));
			}
			const bool repel=contact && threatId==targetId &&
				(target->Core()->HookedPlayer()==id || (target->AvoidHammerReady() &&
				dot(target->Core()->m_Vel-velocity,delta)<-gap*3.f));
			if(repel && g_Config.m_ClAvoidDummyCounter)add({brake,0,0,true,delta},2);
			if(contact && (!front || repel))add({advance,0,0,true,delta},2);
			// Recheck the remaining combo before the seed limit drops it.
			const int age=tick-m_CombatTick;
			if(target && !falling && !stalled && g_Config.m_ClAvoidDummyCombo && m_CombatTick>=0 && age>0 && age<=3 &&
				m_Combat.split<101 && m_LastTarget==targetId && m_LastMode==task && m_LastRescue==rescue)
			{
				Action next=At(m_Combat,age);
				Action later=m_Combat.second;
				if(next.swing || next.hook)next.aim=next.hook?lead:delta;
				if(later.swing || later.hook)later.aim=later.hook?lead:delta;
				CombatPlan tail{next,{},101,m_Combat.kind};
				tail.Append(m_Combat.split-age,later);
				for(size_t i=0;i<m_Combat.starts.size() && m_Combat.starts[i]<101;++i)
					tail.Append(m_Combat.starts[i]-age,m_Combat.extra[i]);
				if(n<(int)candidates.size())
				{
					candidates[n++]=tail;
					// Recheck a productive continuation before the budget cut.
					// A stalled or losing combination has no such priority.
					if(combatLearning && n>2 && m_Learned[targetId][tail.kind]>0.f &&
						m_LastThreat==threatId && !danger)std::swap(candidates[1],candidates[n-1]);
				}
			}
			if(stalled)
			{
				const int side=toward?toward:(delta.x<0?-1:1);
				add({side,1,1,false,vec2(side*0.55f,-1.f)},3);
				add({-side,1,0,false,route},3,{side,0,1,false,lead},3);
			}
			// Give airborne interceptions a slot before any fixed-duration pull.
			if(target && !guardian && g_Config.m_ClAvoidDummyCombatPredict &&
				(target->Core()->m_Vel.y<-2.f || target->Core()->m_HookState==HOOK_GRABBED ||
				(combatLearning && m_Profiles[targetId].lastJump>=0 && tick-m_Profiles[targetId].lastJump<18)))
			{
				const float flight=std::clamp(length(lead)/hookSpeed,1.f,8.f);
				vec2 intercept=lead;
				intercept.y+=0.5f*(float)target->Core()->m_Tuning.m_Gravity*flight*flight;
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
			if(attack)
			{
				const bool attached=self.Core()->HookedPlayer()==targetId;
				const bool push=located && !edge && dot(drive,delta)>0.f;
				if(push)
				{
					// Preserve forward pressure. Test a delayed swing against a closing tee
					// before considering a hook that would undo the push.
					add({advance,0,0,true,delta},2);
					add({0,0,0,true,delta},2);
					if(g_Config.m_ClAvoidDummyCombo)
					{
						const float closing=dot(self.Core()->m_Vel-target->Core()->m_Vel,normalize(delta));
						const int delay=std::clamp(int((gap-36.f)/std::max(6.f,closing)),1,7);
						add({advance,0,0,false,delta},4,{advance,0,0,true,delta},delay);
						if(closing>2.f)add({advance,1,0,true,delta},4,{advance,0,0,true,delta},delay);
					}
				}
				if(edge || attached || (!nav && !push))
				{
					const int release=attached?2:std::clamp(int(gap/hookSpeed)+3,3,7);
					add({advance,0,1,false,lead},1,{brake,0,0,true,delta},release);
					add({brake,0,1,false,lead},1,{brake,0,0,false,delta},attached?1:release+2);
				}
				if(!push)add({advance,route.y<-40.f?1:0,0,true,delta},2);
				if(!falling && (edge || danger))add({brake,1,0,false,delta},0);
			}
			add(stop,0);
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
					const int contactTick=std::clamp((int)(length(delta)/80.f)+1,2,6);
					add({toward,0,1,true,lead},4,{brake,0,0,true,delta},contactTick);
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
			// Do not rank the first moves against a direction already due to reverse.
			const bool imminentReply=(m_Policy&Punish) && g_Config.m_ClAvoidDummyCombatPredict && combatLearning && !returning && !nav &&
				threat==target && gap<120.f && HammerPressure(world,*target) && target->AvoidHammerReady();
			const Reaction seed=(exposed || imminentReply)?Counter:combatLearning && g_Config.m_ClAvoidDummyCombatPredict &&
				m_Profiles[targetId].Likely(tick)==Forecast?Forecast:Observed;
			int completed=0,escapeIndex=-1;
			const auto sampleStart=Clock::now();
			int measuredTicks=0;
			float escapeScore=-1e30f;
			for(int i=0;i<n && i<seedLimit;++i)
			{
				const auto &candidate=candidates[i];
				const auto result=Trial(world,id,targetId,ownerId,task,rescue,candidate.first,
					shortH,m_Follow,previous.m_Fire,i==0?deadline:seedDeadline,&candidate,seed,waypoint,nav,threatId);
				if(!result.complete)break;
				++completed;
				if(result.score>-10000.f)measuredTicks+=shortH;
				if(result.score<=-10000.f)
				{
					if(!candidate.first.swing && !candidate.second.swing && result.score>-30000.f && result.score>escapeScore)
					{escapeScore=result.score;escapeIndex=i;}
					continue;
				}
				Ranked r{i,result.score+(combatLearning?m_Learned[targetId][candidate.kind]:0.f)};
				for(auto &slot:top)if(r.score>slot.score)std::swap(r,slot);
			}
			// In crowded worlds reserve enough time for a complete set
			// of responses. Only count successful full-depth trials; early
			// failures must not make long simulations look cheaper.
			const bool shared=adaptive && m_Shared && !rescue && !danger && !returning;
			const auto sampleTime=Clock::now()-sampleStart;
			// Expand surviving prefixes at successive decision points on the same short horizon.
			// Reserve the final 35% for full trajectories and opponent reactions.
			const auto branchDeadline=start+(deadline-start)*(shared?52:65)/100;
			if(target && power>0 && g_Config.m_ClAvoidDummyCombo && !(adaptive && busy))
			{
				for(int split:{2,4,6,8,10})
				{
					if(split>=shortH || Clock::now()>=branchDeadline)break;
					const auto parents=top;
					for(int j=0;j<(power==2?(adaptive?6:16):4);++j)
					{
						if(parents[j].index<0 || Clock::now()>=branchDeadline)break;
						const auto parent=candidates[parents[j].index];
						if(parent.split!=101 && parent.split>=split)continue;
						const auto prefix=At(parent,split-1);
						const bool interact=!guardian || rescue;
						const Action release{prefix.dir?-prefix.dir:brake,0,0,interact,delta};
						const Action engage{rescue?-toward:desired,0,1,interact,interact?lead:vec2(0,-1)};
						for(const auto &move:{release,engage})
						{
							if(n>=(int)candidates.size() || Clock::now()>=branchDeadline)break;
							if(!move.jump && !prefix.jump && prefix.dir==move.dir && prefix.hook==move.hook &&
								prefix.swing==move.swing && prefix.brakePull==move.brakePull && (!(move.hook || move.swing) || prefix.aim==move.aim))
								continue;
							CombatPlan child=parent;
							if(!child.Append(split,move))continue;
							const auto result=Trial(world,id,targetId,ownerId,task,rescue,child.first,
								shortH,m_Follow,previous.m_Fire,branchDeadline,&child,seed,waypoint,nav,threatId);
							if(!result.complete || result.score<=-10000.f)continue;
							const float score=result.score+(combatLearning?m_Learned[targetId][child.kind]:0.f);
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
			const bool predict=g_Config.m_ClAvoidDummyCombatPredict && (!guardian || threatId>=0);
			const bool counter=g_Config.m_ClAvoidDummyCounter && (!guardian || threatId>=0);
			if(shared && measuredTicks && sampleTime.count()>0)
			{
				const auto left=deadline-Clock::now();
				const int replies=1+int(predict)+int(counter);
				const double affordable=double(std::max<Clock::duration::rep>(0,left.count()))*
					measuredTicks/(double(sampleTime.count())*replies);
				horizon=std::clamp(int(std::min(double(horizon),affordable)),shortH,horizon);
			}
			for(int i=0;i<(power==0?2:power==1?3:4);++i)
			{
				if(top[i].index<0 || Clock::now()>=deadline)break;
				const auto &candidate=candidates[top[i].index];
				auto run=[&](Reaction r){return Trial(world,id,targetId,ownerId,task,rescue,
					candidate.first,horizon,m_Follow,previous.m_Fire,deadline,&candidate,r,waypoint,nav,threatId);};
				const auto a=run(Observed);
				if(!a.complete)break;
				if(a.score<=-10000.f){rejected[top[i].index]=true;continue;}
				const Reaction response=combatLearning?m_Profiles[targetId].Likely(tick):Evade;
				// Replaying the same held direction twice gives identical
				// physics. Keep the saved budget for a different action.
				const auto observed=target?target->AvoidInput():CNetObj_PlayerInput{};
				const bool identical=combatLearning && !Frozen(*target) && !observed.m_Jump && !observed.m_Hook &&
					((response==RunLeft && observed.m_Direction==-1) ||
						(response==RunRight && observed.m_Direction==1));
				// Only skip both reaction replays after observing every
				// simulated tick, including potential unfreeze tiles.
				const bool passive=(a.alwaysFrozen || !target) && threatId<0;
				const auto b=predict && !identical && !passive?run(response):a;
				if(!b.complete)break;
				if(b.score<=-10000.f){rejected[top[i].index]=true;continue;}
				const auto c=counter && !passive?run(Counter):a;
				if(!c.complete)break;
				if(c.score<=-10000.f){rejected[top[i].index]=true;continue;}
				++verified;
				const float score=(pressure?0.8f*a.score+0.2f*b.score:dummy_ai::RobustScore(a.score,b.score,c.score))+
					(combatLearning?m_Learned[targetId][candidate.kind]:0.f);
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
			// No completed prefix means no authority to attack or chase.
			if(!completed)
				chosen={{brake,0,0,false,vec2(0,-1)},{},101,0};
			// When recovering a sliding tee, use spare time to compare
			// pulse lengths and coast to a stop. A time-out keeps the
			// already validated plan, including all counter checks.
			if(returning && pursue && !falling && !busy && power && g_Config.m_ClAvoidDummyCombo &&
				hazard<112.f && gap<300.f && !target->Core()->m_DeepFrozen && threatId<0)
			{
				const int depth=std::min(horizon,16);
				for(int duration:{0,2,4,7,10,14})
				{
					if(duration>=depth || Clock::now()>=deadline)break;
					const Action pull{0,0,1,false,lead,true};
					const CombatPlan finish{duration?pull:stop,stop,duration?duration:101,1};
					const auto test=Trial(world,id,targetId,ownerId,task,false,finish.first,
						depth,m_Follow,previous.m_Fire,deadline,&finish,Observed,{},false,-1,true);
					if(!test.complete)break;
					if(!test.settled)continue;
					chosen=finish;
					break;
				}
			}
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
	struct Squad
	{
		Terrain terrain{};
		dummy_ai::Orders orders{};
		const CCollision *map=nullptr;
		int terrainTick=-1;
		dummy_ai::Roster ids=dummy_ai::EmptyRoster, jobs=dummy_ai::EmptyRoster;
		int tick=-1,mask=0;
		const CCollision *assignmentMap=nullptr;
		std::array<unsigned char,MAX_CLIENTS> availability{};
		std::array<vec2,dummy_ai::Slots> origin{};
		dummy_ai::Roster since=dummy_ai::EmptyRoster,failed=dummy_ai::EmptyRoster,until=dummy_ai::EmptyRoster;
		std::array<bool,MAX_CLIENTS> allies{};
	};
	// Build once for the predicted tick, independent of camera or callback order.
	static const dummy_ai::Roster &AssignRescue(CGameWorld &world,Squad &team,const dummy_ai::Roster &ids,
		int mask,const std::array<bool,MAX_CLIENTS> &allowed)
	{
		const int tick=world.GameTick();
		auto *map=world.Collision();
		// Prediction can replace a snapshot without advancing its tick.
		// Invalidate cached jobs on disappearance, freeze or thaw.
		std::array<unsigned char,MAX_CLIENTS> availability{};
		if(map && mask)
			for(int id=0;id<MAX_CLIENTS;++id)
			{
				if(!allowed[id])continue;
				if(auto *p=world.GetCharacterById(id))availability[id]=Frozen(*p)?2:1;
			}
		const bool same=team.assignmentMap==map && team.ids==ids && team.mask==mask && team.allies==allowed;
		if(same && team.tick==tick && team.availability==availability)return team.jobs;
		const bool continuous=same && team.tick>=0 && team.tick<=tick && tick-team.tick<=2;
		dummy_ai::RescueMatcher match;
		if(!continuous)team.failed=dummy_ai::EmptyRoster;
		team.assignmentMap=map;
		team.availability=availability;
		if(map && mask)
		{
			std::array<CCharacter *,dummy_ai::Slots> rescuers{};
			std::array<bool,dummy_ai::Slots> danger{},exposed{},assessed{};
			for(int s=0;s<dummy_ai::Slots;++s)
			{
				auto *p=world.GetCharacterById(ids[s]);
				if(!(mask&(1<<s)) || !p || Frozen(*p))continue;
				rescuers[s]=p;
			}
			// Most ticks have no endangered allies. Defer the costly threat
			// scan until an eligible pair exists, once per rescuer per tick.
			auto assess=[&](int s,CCharacter *p){
				if(assessed[s])return;
				assessed[s]=true;
				danger[s]=g_Config.m_ClAvoidDummySelfDefense && RiskSoon(world,*p,6);
				if(!g_Config.m_ClAvoidDummySelfDefense || danger[s])return;
				for(int j=0;j<MAX_CLIENTS;++j)
				{
					auto *peer=world.GetCharacterById(j);
					if(!peer || peer==p || allowed[j] || !p->CanCollide(j) || peer->m_FreezeTime || peer->Core()->m_DeepFrozen)continue;
					const bool pull=peer->Core()->HookedPlayer()==p->GetCid();
					if(!pull && ((peer->Core()->m_HookState!=HOOK_FLYING && distance(peer->GetPos(),p->GetPos())>100.f) ||
						map->IntersectLine(p->GetPos(),peer->GetPos(),nullptr,nullptr)))continue;
					if(Vulnerability(world,*p,*peer).ticks){exposed[s]=true;break;}
				}
			};
			for(int i=0;i<MAX_CLIENTS;++i)
			{
				if(!allowed[i])continue;
				auto *p=world.GetCharacterById(i);
				if(!p)continue;
				const bool frozen=Frozen(*p);
				if(!frozen && !(g_Config.m_ClAvoidDummyPredictRescue && (TileRisk(*map,p->GetPos()) || RiskSoon(world,*p,8))))continue;
				std::array<float,dummy_ai::Slots> cost;
				cost.fill(-1.f);
				for(int s=0;s<dummy_ai::Slots;++s)
				{
					auto *r=rescuers[s];
					if(!r || r==p || !r->CanCollide(i))continue;
					const float gap=distance(r->GetPos(),p->GetPos());
					if(gap>g_Config.m_ClAvoidDummyRange)continue;
					assess(s,r);
					if(!dummy_ai::CanAssist(frozen,danger[s]))continue;
					const bool blocked=map->IntersectLine(r->GetPos(),p->GetPos(),nullptr,nullptr)!=0;
					if(blocked && !g_Config.m_ClAvoidDummyNavigation)continue;
					// Prefer a clear route or an existing safe attachment. A small
					// handoff cost keeps near-equal rescuer distances from churning.
					const bool crowded=Lane(world,*r,*p).Blocked(r->GetPos(),p->GetPos());
					const float future=distance(r->GetPos()+r->Core()->m_Vel*4.f,p->GetPos()+p->Core()->m_Vel*4.f);
					cost[s]=dummy_ai::RescueCost(gap,future,blocked,crowded,danger[s],
						continuous && team.jobs[s]==i,r->Core()->HookedPlayer()==i);
					// A blocked and stationary rescuer can yield the job to a
					// second approach. Preserve an attachment and moving detours.
					if(continuous && team.jobs[s]==i && (blocked || crowded) && team.since[s]>=0 &&
						tick-team.since[s]>=24 && distance(team.origin[s],r->GetPos())<12.f &&
						r->Core()->HookedPlayer()!=i)
					{
						team.failed[s]=i;
						team.until[s]=tick+40;
					}
					if((blocked || crowded) && team.failed[s]==i && tick<team.until[s] && r->Core()->HookedPlayer()!=i)
						cost[s]+=g_Config.m_ClAvoidDummyRange+256.f;
					// When a different rescuer is available, prefer a route
					// that avoids an imminent pull or hammer into a hazard.
					if(g_Config.m_ClAvoidDummySelfDefense && !danger[s] && !blocked)
						cost[s]+=exposed[s]?384.f:0.f;
				}
				match.Add(i,frozen,i==ids[0],cost);
			}
		}
		const auto jobs=match.Result();
		for(int s=0;s<dummy_ai::Slots;++s)
		{
			auto *r=world.GetCharacterById(ids[s]);
			if(jobs[s]<0 || !r){team.since[s]=-1;continue;}
			if(!continuous || jobs[s]!=team.jobs[s] || team.since[s]<0 || distance(team.origin[s],r->GetPos())>=12.f)
			{
				team.since[s]=tick;
				team.origin[s]=r->GetPos();
			}
		}
		team.jobs=jobs;
		team.tick=tick;team.mask=mask;team.ids=ids;team.allies=allowed;
		return team.jobs;
	}
	const char *Status()const{return m_Status;}
	void Identity(int id,const char *name)
	{
		if(id<0 || id>=MAX_CLIENTS || std::strcmp(m_Names[id].data(),name)==0)return;
		if(id==m_CommandId && m_Names[id][0])Reset();
		std::snprintf(m_Names[id].data(),m_Names[id].size(),"%s",name);
		m_Watch[id]={};
		m_Profiles[id]={};
		m_Learned[id]={};
		if(m_ObserveId==id)m_ObserveId=m_ObserveTick=-1;
		if(m_RescueId==id)m_RescueId=m_SafeSince=-1;
		if(m_Objective.id==id)m_Objective={};
		if(m_Intercept.id==id)m_Intercept={};
		if(m_Detour.target==id)m_Detour={};
		if(m_Crossing.id==id || m_Crossing.target==id)m_Crossing={};
		if(m_Puller==id)m_Puller=m_PullTick=m_HardPull=-1;
		if(m_LastTarget==id || m_LastThreat==id)m_CombatTick=m_ProgressTick=m_RouteTick=-1;
		if(m_LastThreat==id)m_LastThreat=-1;
		if(m_Travel.id==id)m_Travel={};
		if(m_RouteTarget==id)m_RouteTick=m_RouteTarget=-1;
		if(m_LastTarget==id)m_LastTarget=-1;
		if(m_Owner==id){m_TrailSize=0;m_TrailTick=-1;}
	}
	int LastJump(int id)const{return id>=0 && id<MAX_CLIENTS?m_Profiles[id].lastJump:-1;}
	bool Owned()const{return m_Owned;}
private:
	void StopAction()
	{
		m_Travel={};m_Detour={};m_Crossing={};m_Intercept={};m_Objective={};
		m_Shared=nullptr;m_PeerCount=0;
		m_Inputs={};m_Command={};m_CommandTick=m_RecoveryUntil=-1;
		m_Shocks={};m_Air.id=m_Air.swingId=m_Air.tick=m_Air.swingTick=-1;
		m_Puller=m_PullTick=m_HardPull=-1;
		m_Defense.Reset();m_Watch={};
		m_LastTick=m_LastTarget=m_LastThreat=m_RescueId=m_SafeSince=-1;
		m_LastMode=0;m_LastRescue=m_LastDanger=m_LandingVerified=false;
		m_Action={};m_Combat={};
		m_RouteTick=m_RouteTarget=m_ProgressTick=m_ProgressTarget=-1;
		m_CombatTick=m_ObserveTick=m_LastFireTick=m_ObserveId=m_CombatPower=-1;
		m_ObservedKind=0;m_ObserveDistance=m_BestGap=0.f;
		m_ObserveHazard=m_BestHazard=192.f;
	}
public:
	void Reset()
	{
		StopAction();
		m_Sim.Clear();m_CommandId=-1;m_Status="Off";m_Owned=false;
		m_Learned={};m_Profiles={};m_Names={};m_Allies.fill(false);
		m_TrailTick=m_Owner=-1;m_TrailSize=m_TrailHead=0;
		m_NextWeapon=m_PrevWeapon=0;
	}
	static int Select(CGameWorld &world,int selfId,int ownerId,int mode,const std::array<bool,MAX_CLIENTS>&allowed,float range,int current=-1,int retry=-1,const dummy_ai::Orders *orders=nullptr,Terrain *terrain=nullptr)
	{
		auto *self=world.GetCharacterById(selfId);
		if(!self)return -1;
		int best=-1;
		float score=1e30f;
		for(int id=0;id<MAX_CLIENTS;++id)
		{
			auto *p=world.GetCharacterById(id);
			if(!p || !self->CanCollide(id))continue;
			const bool frozen=Frozen(*p);
			// Check identity and range before rolling a frozen enemy forward.
			// Guardian never predicts a hostile freeze return.
			if(!dummy_ai::Eligible(mode,id,ownerId,selfId,allowed[id],frozen,true))continue;
			const float d=distance(self->GetPos(),p->GetPos());
			if(d>range)continue;
			if(mode!=dummy_ai::Guardian && frozen && !NeedsReturn(*world.Collision(),*p))continue;
			const bool blocked=mode==dummy_ai::Aggressive && world.Collision()->IntersectLine(self->GetPos(),p->GetPos(),nullptr,nullptr);
			if(blocked && !g_Config.m_ClAvoidDummyNavigation)continue;
			float rank=d;
			if(mode==dummy_ai::Guardian && id==ownerId)rank-=range+1.f;
			if(mode==dummy_ai::Aggressive)
			{
				Neighborhood area;
				const bool thaw=g_Config.m_ClAvoidDummyFreezeIntel && p->m_FreezeTime>0 && p->m_FreezeTime<=8 &&
					!p->Core()->m_DeepFrozen && !p->Core()->m_LiveFrozen && !OnFreeze(*world.Collision(),p->GetPos());
				const auto future=thaw?AfterThaw(*world.Collision(),*p,10):p->GetPos()+p->Core()->m_Vel*4.f;
				const float closing=distance(self->GetPos()+self->Core()->m_Vel*4.f,future);
				auto room=[&](vec2 at){
					const unsigned key=unsigned(int(at.x/32))+11u*unsigned(int(at.y/32));
					return DistanceToFreeze(*world.Collision(),at,nullptr,terrain?(*terrain)[key%terrain->size()]:area);
				};
				const float hazard=g_Config.m_ClAvoidDummyFreezeIntel?std::min(room(p->GetPos()),room(future)):0.f;
				rank=dummy_ai::TargetRank(d,closing,hazard,blocked,id==current);
				if(orders && !frozen && id!=retry && d>88.f && self->Core()->HookedPlayer()!=id &&
					dummy_ai::Claimed(*orders,selfId,id,world.GameTick()))rank+=self->Core()->m_Tuning.m_HookLength*0.5f;
				if(id==retry && !blocked)rank-=240.f;
				if(p->m_FreezeTime>0)rank-=120.f+std::max(0,50-p->m_FreezeTime)*2.f;
			}
			if(rank<score){score=rank;best=id;}
		}
		return best;
	}
	CNetObj_PlayerInput Step(CGameWorld &world,int selfId,int ownerId,int mode,
		const std::array<bool,MAX_CLIENTS>&allowed,CNetObj_PlayerInput previous,float frame,CAiBudget *budget=nullptr,bool followMain=false,int maxUs=0,bool rescueEnabled=true,int follow=0,
		Squad *team=nullptr,const dummy_ai::Roster &ids=dummy_ai::EmptyRoster,int mask=0,int slot=-1)
	{
		// Invalidate before reading the trail, assigning credit or taking a
		// frozen/disabled early return. A new actor owns no queued input.
		const int tick=world.GameTick();
		if(tick<m_CombatTick || tick<m_CommandTick || (m_CommandId>=0 && selfId!=m_CommandId))Reset();
		m_PeerCount=0;
		const bool coordinated=team && slot>=0 && slot<dummy_ai::Slots && ids[slot]==selfId;
		if(team && slot>=0 && slot<dummy_ai::Slots)team->orders[slot]={};
		// Preserve packet counters in the trial, including wraparound after a camera switch.
		m_NextWeapon=previous.m_NextWeapon;
		m_PrevWeapon=previous.m_PrevWeapon;
		m_Follow=follow>0?follow:g_Config.m_ClAvoidDummyFollow;
		CAiBudget::Scope charge(budget,CAiBudget::Dummy,world.GameTick(),frame);
		m_End=charge.Deadline();
		if(maxUs>0)m_End=std::min(m_End,Clock::now()+std::chrono::microseconds(maxUs));
		m_Owned=true;
		CNetObj_PlayerInput neutral{};
		neutral.m_PlayerFlags=PLAYERFLAG_PLAYING;neutral.m_TargetY=-1;
		neutral.m_NextWeapon=m_NextWeapon;neutral.m_PrevWeapon=m_PrevWeapon;
		neutral.m_Fire=dummy_ai::Fire(previous.m_Fire,false,INPUT_STATE_MASK);
		auto *self=world.GetCharacterById(selfId);
		auto *owner=world.GetCharacterById(ownerId);
		const bool recover=!owner && self && mode!=dummy_ai::Off && ownerId==m_Owner &&
			(followMain || mode==dummy_ai::Guardian || mode==dummy_ai::Hybrid) &&
			g_Config.m_ClAvoidDummyNavigation && m_TrailSize && world.GameTick()>=m_TrailTick &&
			world.GameTick()-m_TrailTick<=world.GameTickSpeed() && selfId==m_CommandId;
		if(!self || (!owner && !recover) || !world.Collision() || mode==dummy_ai::Off)
		{
			Reset();
			m_Owned=true;
			m_Status="Waiting";
			return neutral;
		}
		if(Frozen(*self))
		{
			if(m_CombatTick>=0 && tick-m_CombatTick<=4 && m_LastMode==dummy_ai::Aggressive &&
				m_ObserveId>=0 && m_ObserveId==m_LastTarget && g_Config.m_ClAvoidDummyLearning)
				m_Learned[m_ObserveId][m_ObservedKind]=dummy_ai::Learn(m_Learned[m_ObserveId][m_ObservedKind],-120.f);
			StopAction();
			m_Status="Frozen";
			return neutral;
		}
		if(!recover && (m_Owner!=ownerId || world.GameTick()<m_TrailTick || world.GameTick()-m_TrailTick>20))
		{
			m_TrailSize=m_TrailHead=0;
			m_TrailTick=m_RouteTick=-1;
			m_Owner=ownerId;
		}
		if(owner && g_Config.m_ClAvoidDummyNavigation && !Frozen(*owner) && !TileRisk(*world.Collision(),owner->GetPos()) &&
			(m_TrailTick<0 || world.GameTick()-m_TrailTick>=3))
		{
			if(m_TrailSize && distance(m_Trail[(m_TrailHead+63)%64],owner->GetPos())>256.f)m_TrailSize=0;
			m_Trail[m_TrailHead]=owner->GetPos();
			m_TrailHead=(m_TrailHead+1)%64;
			m_TrailSize=std::min(64,m_TrailSize+1);
			m_TrailTick=world.GameTick();
		}
		// Static tile queries only. Never share entity state, inputs, or
		// activation of switches. Refresh before ANY early tactical path.
		m_Shared=team?&team->terrain:nullptr;
		if(!team || team->terrainTick!=world.GameTick() || team->map!=world.Collision())
		{
			for(auto &area:team?team->terrain:m_Nearby)area.count=-1;
			if(team){team->orders={};team->map=world.Collision();team->terrainTick=world.GameTick();}
		}
		m_Allies=allowed;
		if(ownerId>=0 && ownerId<MAX_CLIENTS)m_Allies[ownerId]=true;
		const float range=g_Config.m_ClAvoidDummyRange;
		if(coordinated)
		{
			for(int s=0;s<dummy_ai::Slots;++s)
			{
				auto &p=team->orders[s];
				if(!p.Current(ids[s],tick) || p.id==selfId || !Allied(p.id)){p={};continue;}
				auto *ally=world.GetCharacterById(p.id);
				if(!ally || Frozen(*ally)){p={};continue;}
				m_Peers[m_PeerCount++]=p;
			}
		}
		int assigned=-2;
		if(coordinated)
			assigned=AssignRescue(world,*team,ids,mask,m_Allies)[slot];
		int rescueId=-1;
		float rescueRank=1e30f;
		if(rescueEnabled && dummy_ai::RescueEnabled(mode,g_Config.m_ClAvoidDummyAutoRescue))
		{
			// The team matcher already selected at most one eligible ID.
			const int only=assigned>=0?assigned:m_RescueId;
			const int first=assigned==-2?0:only;
			const int stop=assigned==-2?MAX_CLIENTS:only+1;
			for(int i=first;i>=0 && i<stop && i<MAX_CLIENTS;++i)
			{
				if(i==selfId || !Allied(i))continue;
				auto *p=world.GetCharacterById(i);
				if(!p || !self->CanCollide(i))continue;
				const float d=distance(self->GetPos(),p->GetPos());
				if(d>range)continue;
				const bool frozen=Frozen(*p);
				const bool risk=!frozen && g_Config.m_ClAvoidDummyPredictRescue && (TileRisk(*world.Collision(),p->GetPos()) || RiskSoon(world,*p,8));
				if(assigned==-1 && (frozen || risk))continue;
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
		Pressure field;
		ThreatSet threats;
		auto *group=g_Config.m_ClAvoidMultiThreat?&threats:nullptr;
		int threat=Threat(world,*self,field,rescue,group);
		if(group && group->size<2)group=nullptr;
		int task=mode==dummy_ai::Guardian||rescue?dummy_ai::Guardian:dummy_ai::Aggressive;
		// Keep observing previous opponents while fighting the next one.
		int retry=-1;
		bool watching=false;
		if(mode!=dummy_ai::Guardian)
		for(int i=0;i<MAX_CLIENTS;++i)
		{
			auto &watch=m_Watch[i];
			const bool recent=m_LastMode==dummy_ai::Aggressive && m_LastTarget==i && m_CombatTick>=0;
			if(!recent && !watch.ticks)continue;
			auto *p=world.GetCharacterById(i);
			if(!p || allowed[i] || i==ownerId || i==selfId || !self->CanCollide(i)){watch={};continue;}
			const bool inside=(p->m_FreezeTime>0 || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen) && OnFreeze(*world.Collision(),p->GetPos()) &&
				!NeedsReturn(*world.Collision(),*p);
			if(!inside && watch.ticks && watch.ticks<180 && world.GameTick()>=watch.last &&
				world.GameTick()-watch.last<=1)retry=i;
			if(recent && !watch.ticks)watch.kind=m_ObservedKind;
			if(watch.Observe(world.GameTick(),inside) && g_Config.m_ClAvoidDummyLearning)
				m_Learned[i][watch.kind]=dummy_ai::Learn(m_Learned[i][watch.kind],100.f);
			watching|=watch.ticks>0 && watch.ticks<180;
		}
		if(recover && !rescue)task=dummy_ai::Guardian;
		int targetId=rescue?rescueId:task==dummy_ai::Guardian?ownerId:
			Select(world,selfId,ownerId,dummy_ai::Aggressive,allowed,range,m_LastMode==task?m_LastTarget:-1,retry,m_PeerCount?&team->orders:nullptr,m_Shared?m_Shared:&m_Nearby);
		if(group && task==dummy_ai::Aggressive)
		{
			const auto &urgent=group->top[0];
			threat=urgent.id;
			auto *focus=world.GetCharacterById(threat);
			if(urgent.score>0.f && !Frozen(*focus) && distance(self->GetPos(),focus->GetPos())<=range)
				targetId=threat;
		}
		if(!recover && !rescue && ownerId!=selfId && followMain && (targetId<0 || distance(self->GetPos(),owner->GetPos())>m_Follow+128.f))
		{task=dummy_ai::Guardian;targetId=ownerId;}
		if(mode==dummy_ai::Hybrid && targetId<0 && ownerId!=selfId){task=dummy_ai::Guardian;targetId=ownerId;}
		// A temporary leash back to the owner must not suppress a
		// counter against the nearest pursuer. Explicit Guardian and rescue
		// still keep all attackers in their defensive replay.
		if(task==dummy_ai::Guardian && mode!=dummy_ai::Guardian && !rescue)group=nullptr;
		using Role=dummy_ai::Role;
		Role role=rescue?Role::Rescue:task==dummy_ai::Guardian?Role::Defend:Role::Attack;
		if(coordinated && task==dummy_ai::Aggressive && !rescue && !followMain &&
			!field.pulls && field.melee<0 && self->Core()->HookedPlayer()<0)
		{
			// Cover an ally under tension before committing another bot to
			// a distant fight. Never change an explicit Guardian assignment.
			if(group)for(int j=0;j<group->size;++j)
			{
				const int foe=group->top[j].id;
				auto *p=world.GetCharacterById(foe);
				if(!p || Allied(foe) || foe==ownerId || Frozen(*p) || !Allied(p->Core()->HookedPlayer()) ||
					distance(self->GetPos(),p->GetPos())>range ||
					dummy_ai::Claimed(team->orders,selfId,foe,tick))continue;
				role=Role::Defend;targetId=foe;break;
			}
			if(role==Role::Attack && targetId>=0 && dummy_ai::Claimed(team->orders,selfId,targetId,tick))
			{
				auto *enemy=world.GetCharacterById(targetId);
				if(enemy && distance(self->GetPos(),enemy->GetPos())>self->Core()->m_Tuning.m_HookLength)
				{
					for(int j=0;j<m_PeerCount;++j)
					{
						const auto &lead=m_Peers[j];
						if(lead.target!=targetId || lead.role!=Role::Attack || !world.GetCharacterById(lead.id))continue;
						role=Role::Support;task=dummy_ai::Guardian;targetId=lead.id;break;
					}
				}
			}
		}
		const bool verify=rescue && m_SafeSince>=0;
		auto *target=world.GetCharacterById(targetId);
		auto *peer=world.GetCharacterById(threat);
		const bool pressured=peer && (peer->Core()->HookedPlayer()==selfId ||
			(distance(self->GetPos(),peer->GetPos())<80.f && peer->AvoidHammerReady()));
		// The 14-tick replay includes the identical 9-tick prefix.
		const int sweep=pressured?14:9;
		const bool defenseEnabled=g_Config.m_ClAvoidDummySelfDefense;
		const bool collisionAhead=defenseEnabled && RiskSoon(world,*self,sweep);
		const bool defend=defenseEnabled && (collisionAhead ||
			(pressured && TileRisk(*world.Collision(),self->GetPos()+self->Core()->m_Vel*4.f)));
		const auto end=std::min(m_End,Clock::now()+std::chrono::microseconds(
			std::clamp(g_Config.m_ClAvoidDummyBudget,500,frame>0.019f?1150:1850)));
		const bool protect=g_Config.m_ClAvoidDummySelfDefense;
		const bool flank=protect && ((field.count>1 && (field.pulls || (!rescue && field.reset) || field.melee>=0)) ||
			(rescue && (field.melee>=0 || field.pulls>1 || field.imminent)));
		// In close combat a single short pull is weaker than ground
		// acceleration. Allow the existing counter-attack with Avoid.
		auto *caster=world.GetCharacterById(field.caster);
		const bool controlled=!rescue && field.pulls<=1 &&
			(!caster || std::abs(caster->GetPos().x-self->GetPos().x)*1.5f*caster->Core()->m_Tuning.m_HookDragAccel <
				self->Core()->m_Tuning.m_GroundControlAccel*caster->Core()->m_Tuning.m_HookLength);
		// Avoid oscillating between fighting and retreat as hook length
		// changes near the braking threshold or the caster releases.
		if(m_CommandId!=selfId || tick<m_HardPull)m_HardPull=-1;
		if(flank && !rescue && !controlled)m_HardPull=tick;
		const bool recovering=m_HardPull>=0 && tick-m_HardPull<12;
		const bool guard=(group && protect && (field.pulls || field.melee>=0)) || (flank && (!controlled || recovering || field.count>2)) || (protect && rescue && defend);
		const auto *core=self->Core();
		bool lowRoof=false;
		if(protect && !guard && !pressured && !rescue && !self->IsGrounded() &&
			core->HookedPlayer()<0 && core->m_Vel.y<6.f && (core->m_HookState==HOOK_GRABBED || core->m_Vel.y<-4.f))
		{
			for(int up=16;up<=160;up+=24)
			{
				const vec2 at=self->GetPos()-vec2(0,up);
				if(world.Collision()->CheckPoint(at))break;
				if(TileRisk(*world.Collision(),at)){lowRoof=true;break;}
			}
		}
		// After releasing a terrain hook momentum persists until landing.
		// Ordinary combat jumps stay with the combat and short-range defense planners.
		if(self->IsGrounded() || core->HookedPlayer()>=0 || tick<m_Air.swingTick)
			m_Air.swingId=-1;
		else if(core->m_HookState==HOOK_GRABBED)
		{
			m_Air.swingId=selfId;
			m_Air.swingTick=tick;
		}
		const bool swinging=m_Air.swingId==selfId && tick-m_Air.swingTick<32;
		const bool flight=lowRoof || (swinging && protect && !guard && !self->IsGrounded() && core->HookedPlayer()<0 &&
			(core->m_Jumped&2) && !pressured && !rescue && (core->m_Vel.y>=0 || m_Air.id==selfId) &&
			(defend || RiskSoon(world,*self,24) || m_Air.id==selfId));
		const bool impulse=protect && g_Config.m_ClAvoidAntiPush && m_Shocks.id==selfId && !m_Shocks.invalid &&
			m_Shocks.tick+1==tick && (m_Shocks.period || m_Shocks.vel.y-core->m_Vel.y>3.f ||
				(m_Shocks.last>=0 && tick-m_Shocks.last<8 && m_Shocks.force.y<-3.f && core->m_Vel.y<-2.f));
		if(defend || guard || flight || impulse)
		{
			const auto now=Clock::now();
			if(now<end)m_End=now+(end-now)*(guard && !rescue?4:flight?3:impulse?3:7)/10;
		}
		ObserveControl(*self,tick);
		m_LandingVerified=false;
		const int priorFireTick=m_LastFireTick;
		auto record=[&](CNetObj_PlayerInput command,bool checked=false){
			m_LastFireTick=priorFireTick;
			m_End=end;
			// Include fast paths and same-tick rescue commands in the final check.
			const auto now=Clock::now();
			const auto defenseEnd=defend && now<end?now+(end-now)*3/4:end;
			if(guard && now<defenseEnd && Guard(world,*self,target,ownerId,task,rescue&&!verify,
				field,group,previous.m_Fire,defenseEnd,command))
			{
				m_Intercept={};
				m_Crossing={};
				m_CombatTick=-1;
				m_Status="DEFEND: flank";
			}
			if(!flight || command.m_Fire!=previous.m_Fire)m_Air.id=-1;
			const bool canBrace=protect && !m_LandingVerified && !guard && !field.pulls &&
				field.melee<0 && command.m_Fire==previous.m_Fire;
			if(!m_LandingVerified && flight && !(impulse && canBrace && core->m_Vel.y<-2.f) &&
				command.m_Fire==previous.m_Fire && Flight(world,*self,command,defenseEnd))
			{
				m_Intercept={};m_Crossing={};m_CombatTick=-1;
				m_Status="DEFEND: flight";
			}
			bool braced=false;
			if(canBrace && CAvoid::Brace(m_Shocks,world,m_Sim,*self,command,!rescue && !(command.m_Fire&1),end))
			{
				m_Air.id=-1;m_Intercept={};m_Crossing={};m_CombatTick=-1;
				braced=m_Shocks.verified;
				m_Status="DEFEND: impulse";
			}
			const auto forecastPacket=command;
			// A constant-input replay would cancel a scheduled second jump.
			// An exact remaining landing trajectory is stronger evidence.
			const bool landing=m_LandingVerified && m_Crossing.tick>=0 && !field.pulls && !field.imminent &&
				(!pressured || (peer && peer->GetCid()==m_Crossing.target && !(peer->AvoidInput().m_Fire&1)));
			if(defend && !braced && !landing && (!checked || guard || flight || impulse || field.count>1) && Clock::now()<end)
			{
				// Share the actual Avoid engine but never its manual player's
				// history or budget. A changed aim cannot redirect a swing.
				auto safe=command;
				const bool firing=command.m_Fire!=previous.m_Fire;
				if(m_Defense.Override(world,selfId,safe,0,frame,firing,nullptr,(impulse || lowRoof)?Clock::now()+(end-Clock::now())/2:end,team && rescue))
				{
					Action step{safe.m_Direction,safe.m_Jump,safe.m_Hook,false,vec2(safe.m_TargetX,safe.m_TargetY)};
					if((!firing || (safe.m_TargetX==command.m_TargetX && safe.m_TargetY==command.m_TargetY)) &&
						SafeHook(world,*self,target,step,task==dummy_ai::Guardian,rescue&&!verify))
					{
						command=safe;
						m_CombatTick=-1;
						m_Status="DEFEND: Avoid";
					}
					else m_Defense.Reset();
				}
			}
			const int predictedHook=command.m_Hook, predictedFire=command.m_Fire;
			// This is the last mutable packet. An escape must not introduce
			// an ally hook, even after aim quantization or a deadline.
			if(command.m_Hook && !SafeHook(world,*self,target,
				{command.m_Direction,command.m_Jump,1,false,vec2(command.m_TargetX,command.m_TargetY)},
				task==dummy_ai::Guardian,rescue&&!verify))
				command.m_Hook=0;
			if(task==dummy_ai::Aggressive && dummy_ai::Tapped(previous.m_Fire,command.m_Fire))
			{
				// Guard or Avoid may replace the original command. Verify
				// the final wire packet, including collateral timer hits.
				const auto center=avoid_hammer::Center({command.m_TargetX,command.m_TargetY},self->GetProximityRadius());
				for(int j=0;j<MAX_CLIENTS;++j)
				{
					auto *other=world.GetCharacterById(j);
					if(!other || other==self || !self->CanCollide(j))continue;
					const auto d=other->GetPos()-self->GetPos();
					if(!avoid_hammer::Protected(center,d.x,d.y,self->GetProximityRadius()*.5f+other->GetProximityRadius()))continue;
					if(Allied(j) || (Frozen(*other) && (other!=target || Clock::now()>=end || !ImmediateReturn(world,*self,*other,command))))
					{
						command.m_Fire=previous.m_Fire;
						m_CombatTick=-1;
						break;
					}
				}
			}
			// Never learn an external force from our own final override.
			if(m_Shocks.tick==tick && (forecastPacket.m_Direction!=command.m_Direction ||
				forecastPacket.m_Jump!=command.m_Jump || forecastPacket.m_Hook!=command.m_Hook ||
				forecastPacket.m_Fire!=command.m_Fire || (command.m_Hook &&
				(forecastPacket.m_TargetX!=command.m_TargetX || forecastPacket.m_TargetY!=command.m_TargetY))))
				m_Shocks.invalid=true;
			// A forecast for the pre-filter packet cannot diagnose a push.
			if(team && rescue && (command.m_Hook!=predictedHook || command.m_Fire!=predictedFire))m_Defense.Reset();
			if(command.m_Hook!=predictedHook || command.m_Fire!=predictedFire)m_CombatTick=-1;
			if(command.m_Fire!=previous.m_Fire)m_LastFireTick=tick;
			if(coordinated)team->orders[slot]={selfId,tick,targetId,role,command.m_Direction,
				command.m_Jump,command.m_Hook,command.m_TargetX,command.m_TargetY};
			m_Inputs.Record(tick,command);
			m_Command=command;
			m_CommandTick=tick;
			m_CommandId=selfId;
			return command;
		};
		if(recover && !rescue)
		{
			auto command=neutral;
			const auto last=m_Trail[(m_TrailHead+63)%64];
			if(!guard && !TileRisk(*world.Collision(),last))
				Traverse(world,*self,last,ownerId,previous.m_Fire,std::min(m_End,end),command);
			m_Status="FOLLOW: reacquire";
			m_CombatTick=-1;m_Crossing={};m_Intercept={};
			return record(command);
		}
		if(protect && !guard && task==dummy_ai::Aggressive && target && target==peer &&
			!Frozen(*peer) && field.count==1 && g_Config.m_ClAvoidDummyCounter)
		{
			const auto d=peer->GetPos()-self->GetPos();
			const int side=d.x>0.f?1:-1;
			auto &map=*world.Collision();
			const auto pos=self->GetPos();
			const bool lift=d.y<-18.f && (field.pulls || peer->Core()->m_Vel.y<-4.f);
			// A simultaneous hit can lift both players into a low strip.
			// Check the escape lane while the opponent is still approaching.
			if((m_Policy&Roof) && self->IsGrounded() && peer->AvoidHammerReady() &&
				!defend && !lift && std::abs(d.y)<32.f && std::abs(d.x)<195.f &&
				g_Config.m_ClAvoidDummyCombatPredict && g_Config.m_ClAvoidDummyFreezeIntel)
			{
				auto overhead=[&](vec2 at){
					return OnFreeze(map,at-vec2(0,24)) || OnFreeze(map,at-vec2(0,50)) ||
						OnFreeze(map,at-vec2(0,78));
				};
				const vec2 approach=pos+vec2(side*std::clamp(std::abs(d.x)*.5f,12.f,64.f),0);
				if(overhead(pos) || overhead(approach))
				{
					for(int step=0;step<=5;++step)
					{
						const vec2 clear=pos-vec2(side*step*32,0);
						if(TileRisk(map,clear) || map.TestBox(clear,CCharacterCore::PhysicalSizeVec2()) ||
							!map.CheckPoint(clear+vec2(0,20)))break;
						if(overhead(clear) || overhead(clear+vec2(side*12,0)))continue;
						const bool swing=CanSwing(world,*self,*peer,d,false,ownerId);
						const int steer=step || side*core->m_Vel.x>1.f?-side:0;
						const Action draw{steer,0,!swing,swing,d,true};
						const Action counter{0,0,0,true,d};
						const CombatPlan plan{draw,counter,std::clamp(step*3+2,2,9),4};
						const auto limit=std::min(m_End,Clock::now()+std::chrono::microseconds(330));
						bool safe=true;
						for(auto reply:{GroundReply,Observed})
						{
							const auto probe=Trial(world,selfId,targetId,ownerId,task,false,draw,13,m_Follow,
								previous.m_Fire,limit,&plan,reply,{},false,targetId,false,true);
							if(!probe.complete || probe.score<=-10000.f){safe=false;break;}
						}
						if(safe)
						{
							m_Intercept={};m_Crossing={};m_CombatTick=-1;
							m_Status="DEFEND: roof spacing";
							return record(Input(world,*self,peer,draw,previous.m_Fire,false,ownerId));
						}
						break;
					}
				}
			}
			if((lift || field.melee>=0) && length(d)<245.f &&
				(OnFreeze(map,pos-vec2(0,24)) || OnFreeze(map,pos-vec2(0,52)) || OnFreeze(map,pos-vec2(0,80))))
			{
				// Leave a short overhang on the attacker's side. Stay on
				// the floor and keep the hook available for a counter.
				int escape=0;
				if(lift)
					for(int step=1;step<=5 && !escape;++step)
						for(int dir:{side,-side})
						{
							const auto at=pos+vec2(dir*step*32,0);
							if(!map.CheckPoint(at) && !TileRisk(map,at) &&
								!map.IntersectLine(pos,at,nullptr,nullptr) &&
								!OnFreeze(map,at-vec2(0,24)) && !OnFreeze(map,at-vec2(0,52)) &&
								!OnFreeze(map,at-vec2(0,80))){escape=dir;break;}
						}
				const bool hit=CanSwing(world,*self,*peer,d,false,ownerId);
				if(hit || escape)
				{
					const Action counter{escape?escape:-side,0,!hit && d.y<-35.f,hit,d};
					const CombatPlan burst{counter,{},3,2};
					const auto check=Trial(world,selfId,targetId,ownerId,task,false,counter,10,m_Follow,
						previous.m_Fire,end,&burst,Observed,{},false,-1,false,true);
					if(check.complete && check.score>-10000.f)
					{
						m_CombatTick=-1;m_Intercept={};m_Crossing={};
						m_Status=hit?"DEFEND: repel":"DEFEND: clear roof";
						return record(Input(world,*self,peer,counter,previous.m_Fire,false,ownerId));
					}
				}
			}
		}
		// Once a victim falls into a pit, its timer can keep running
		// below the freeze strip. Do not follow it off the bank just
		// because its center has left the strip. Recheck at every tick.
		if(protect && !guard && !rescue && task==dummy_ai::Aggressive && target &&
			Frozen(*target) && target->m_FreezeTime>0 && self->IsGrounded() &&
			target->GetPos().y>self->GetPos().y+self->GetProximityRadius() && !field.count)
		{
			const auto d=target->GetPos()-self->GetPos();
			const int side=d.x>0?1:-1;
			auto &map=*world.Collision();
			bool hazard=false;
			for(float y=0;y<=std::min(d.y+16.f,192.f);y+=16.f)
			{
				const vec2 point(target->GetPos().x,self->GetPos().y+y);
				if(map.CheckPoint(point))break;
				if(OnFreeze(map,point)){hazard=true;break;}
			}
			if(hazard)
			{
				const int brake=side*core->m_Vel.x>1.f?-side:0;
				const Action stay{brake,0,0,false,d};
				const CombatPlan stop{stay,{},1,0};
				const auto test=Trial(world,selfId,-1,ownerId,task,false,stay,12,m_Follow,
					previous.m_Fire,std::min(m_End,end),&stop);
				if(test.complete && test.score>-10000.f)
				{
					m_CombatTick=-1;m_Intercept={};m_Crossing={};
					m_Status="VERIFY: hold bank";
					return record(Input(world,*self,nullptr,stay,previous.m_Fire,false,ownerId));
				}
			}
		}
		// The pursued tee may freeze before we touch down. Finish a
		// verified landing even if target selection has already moved on.
		if(protect && !guard && m_Crossing.tick>=0 && m_Crossing.target!=targetId &&
			g_Config.m_ClAvoidDummyNavigation && !self->IsGrounded())
		{
			auto *original=world.GetCharacterById(m_Crossing.target);
			auto command=neutral;
			if(original && Frozen(*original) && !Allied(m_Crossing.target) &&
				Approach(world,*self,*original,ownerId,false,previous.m_Fire,std::min(m_End,end),command))
			{
				m_Intercept={};m_CombatTick=-1;
				m_Status="ROUTE: land";
				return record(command);
			}
		}
		if(protect && target && !guard && g_Config.m_ClAvoidDummyNavigation &&
			(m_Crossing.tick>=0 || distance(self->GetPos(),target->GetPos())>
				(targetId==ownerId && !rescue?std::max(100.f,float(m_Follow)):100.f)))
		{
			auto command=neutral;
			if(Approach(world,*self,*target,ownerId,task==dummy_ai::Guardian,previous.m_Fire,std::min(m_End,end),command))
			{
				m_Intercept={};m_CombatTick=-1;
				m_Status=m_Crossing.tick>=0?"ROUTE: crossing":"ROUTE: approach";
				return record(command);
			}
		}
		else m_Crossing={};
		if(task==dummy_ai::Guardian && !rescue && target && target!=self && !guard && !defend &&
			g_Config.m_ClAvoidDummyNavigation && distance(self->GetPos(),target->GetPos())>m_Follow &&
			(world.Collision()->IntersectLine(self->GetPos(),target->GetPos(),nullptr,nullptr) ||
				target->GetPos().y<self->GetPos().y-80.f))
		{
			auto command=neutral;
			if(Traverse(world,*self,target->GetPos(),ownerId,previous.m_Fire,std::min(m_End,end),command))
			{
				m_CombatTick=-1;m_Intercept={};
				m_Status="FOLLOW: traverse";
				return record(command);
			}
		}
		if(task==dummy_ai::Aggressive && m_Intercept.id>=0 && (!m_Intercept.evade || m_Intercept.bait) &&
			tick>=m_Intercept.last && tick-m_Intercept.last<=1 && threat<0)
		{
			auto *landed=world.GetCharacterById(m_Intercept.id);
			if(landed && !Allied(m_Intercept.id) && Frozen(*landed) &&
				OnFreeze(*world.Collision(),landed->GetPos()) &&
				m_Intercept.side*(m_Intercept.edge-self->GetPos().x)<48.f)
			{
				// Separate before the descending tee hits our head.
				const bool overshoot=m_Intercept.side*landed->Core()->m_Vel.x>1.f &&
					NeedsReturn(*world.Collision(),*landed);
				const Action leave{-m_Intercept.side,0,overshoot,false,landed->GetPos()-self->GetPos(),true};
				const CombatPlan plan{leave,{},5,0};
				const auto test=Trial(world,selfId,m_Intercept.id,ownerId,task,false,leave,10,m_Follow,
					previous.m_Fire,end,&plan,Observed,{},false,-1,false,true);
				if(test.complete && test.score>-10000.f)
				{
					m_Intercept.last=tick;
					m_CombatTick=-1;
					m_Status="ATTACK: clear landing";
					return record(Input(world,*self,landed,leave,previous.m_Fire,false,ownerId));
				}
			}
		}
		// Reconstruct at most eight queued ticks for solo pursuits.
		// Keep competing pulls on the joint recovery controller.
		const int queued=m_Inputs.PursuitDelay();
		const bool canIntercept=!m_Inputs.Settling(tick) &&
			(queued?(field.count==1 && !field.pulls && queued<=8):tick>=m_RecoveryUntil);
		if(!guard && canIntercept && task==dummy_ai::Aggressive && target && !Frozen(*target) && threat==targetId &&
			g_Config.m_ClAvoidDummyCombatPredict && g_Config.m_ClAvoidDummyCounter &&
			g_Config.m_ClAvoidDummyLearning && g_Config.m_ClAvoidDummyFreezeIntel &&
			g_Config.m_ClAvoidDummyCombo && g_Config.m_ClAvoidDummySelfDefense)
		{
			auto &model=m_Profiles[targetId];
			if(tick<model.tick || tick-model.tick>150)m_Learned[targetId]={};
			model.Update(*target,tick);
			CNetObj_PlayerInput action{};
			if(InterceptStep(world,*self,*target,ownerId,previous.m_Fire,
				std::min(end,Clock::now()+std::chrono::microseconds(!m_Intercept.planned?750:350)),action,field.count==1))
				return record(action,true);
		}
		else m_Intercept={};
		auto out=CombatStep(world,*self,target,ownerId,previous,frame,task,rescue&&!verify,threat,defenseEnabled && !collisionAhead?sweep:0,field.count==1 && !field.pulls);

		if(watching && targetId<0 && task==dummy_ai::Aggressive && !m_LastDanger)
		{
			m_Status="VERIFY FREEZE";
			// Stop drifting into a settled target after releasing the hook.
			if(!defend && Clock::now()<end && !self->IsGrounded() && threat<0 && !out.m_Hook && !out.m_Jump &&
				std::abs(self->Core()->m_Vel.x)>1.f)
			{
				const Action brake{self->Core()->m_Vel.x>0.f?-1:1,0,0,false,vec2(0,-1)};
				const CombatPlan stop{brake,{},1,0};
				const auto test=Trial(world,selfId,-1,ownerId,task,false,brake,12,m_Follow,previous.m_Fire,end,&stop);
				if(test.complete && test.score>-10000.f)out.m_Direction=brake.dir;
			}
		}
		if(verify && !m_LastDanger)m_Status="RETREAT: verify";
		return record(out);
	}
};
