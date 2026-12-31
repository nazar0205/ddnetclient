#pragma once
#include "avoid_search.h"
#include "ai_budget.h"
#include <array>
#include <chrono>
#include <engine/shared/config.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>
#include <game/mapitems.h>

class CAirHold
{
	using Clock=std::chrono::steady_clock;
	CGameWorld m_Sim;
	vec2 m_Goal=vec2(0,0);
	int m_Id=-1,m_Tick=-1,m_ManualDir=0,m_ClimbDir=0;
	float m_ClimbUntilX=0.f;
	avoid::Action m_Action{};
	bool m_Active=false,m_Valid=false;
	vec2 m_SourcePos{},m_SourceVel{};
	vec2 m_SourceAnchor{},m_SourceDirection{};
	int m_SourceHook=-1,m_SourceJump=-1,m_SourceRopeTick=-1;
	const char *m_Status="HOLD OFF";
	static bool Hazard(CCollision &map,vec2 pos)
	{
		// Normal/deep/live freeze uses the center tile. Only death
		// uses four offset probes. Keep the actual swept tile handling
		// in the detached world and guard its final deferred position.
		const int idx=map.GetPureMapIndex(pos);
		for(int tile:{map.GetTileIndex(idx),map.GetFrontTileIndex(idx)})
			if(tile==TILE_FREEZE || tile==TILE_DFREEZE || tile==TILE_LFREEZE || tile==TILE_DEATH)return true;
		const float r=CCharacterCore::PhysicalSize()/3.f;
		for(float x:{-r,r})for(float y:{-r,r})
			if(map.GetCollisionAt(pos.x+x,pos.y+y)==TILE_DEATH ||
				map.GetFrontCollisionAt(pos.x+x,pos.y+y)==TILE_DEATH)return true;
		return false;
	}
	static bool Clear(CCollision &map,vec2 pos)
	{
		return pos.x>=16.f && pos.y>=16.f &&
			pos.x<map.GetWidth()*32.f-16.f && pos.y<map.GetHeight()*32.f-16.f &&
			!map.TestBox(pos,CCharacterCore::PhysicalSizeVec2()) && !Hazard(map,pos);
	}
	// Find the first accessible height above a forward obstruction.
	// This is a geometric hint; every outgoing action still needs a
	// completed physics rollout, so an unreachable ledge is not a teleport.
	static bool ClimbGoal(CCollision &map,vec2 pos,int dir,float &height)
	{
		if(!dir)return false;
		const vec2 ahead(dir*48.f,0.f);
		if(Clear(map,pos+ahead*0.5f) && Clear(map,pos+ahead))return false;
		for(int lift=16;lift<=192;lift+=16)
		{
			const vec2 upper=pos-vec2(0.f,(float)lift);
			if(!Clear(map,upper))break;
			if(Clear(map,upper+ahead*0.5f) && Clear(map,upper+ahead) &&
				Clear(map,upper+vec2(dir*80.f,0.f)))
			{height=upper.y;return true;}
		}
		return false;
	}
	static bool Unsafe(CCharacter &p)
	{
		const auto *k=p.Core();
		if(p.m_FreezeTime || k->m_DeepFrozen || k->m_LiveFrozen || k->m_IsInFreeze ||
			p.GameLayerClipped(k->m_Pos))return true;
		return Hazard(*p.Collision(),k->m_Pos);
	}
	static void Write(CNetObj_PlayerInput &in,avoid::Action a)
	{
		in.m_Direction=a.dir;in.m_Jump=a.jump;in.m_Hook=a.hook;
		if(a.hook){in.m_TargetX=a.x;in.m_TargetY=a.y;}
	}
	bool Trial(CGameWorld &world,int id,CNetObj_PlayerInput in,const avoid::Candidate &plan,
		int horizon,Clock::time_point deadline,float &score,float bound)
	{
		if(Clock::now()>=deadline)return false;
		m_Sim.CopyWorldAvoid(&world);
		m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=id;
		auto &cfg=m_Sim.m_WorldConfig;
		cfg.m_PredictEvents=false;
		cfg.m_PredictTiles=cfg.m_PredictDDRace=true;
		cfg.m_PredictFreeze=1;
		float total=0.f;
		int hookEdges=0;
		bool held=world.GetCharacterById(id)->Core()->m_HookState==HOOK_GRABBED;
		bool attached=false;
		const float speed=(float)g_Config.m_ClAvoidAirHoldMoveSpeed;
		const bool travel=m_ManualDir!=0;
		const auto initial=m_Sim.GetCharacterById(id);
		if(!initial)return false;
		const vec2 start=initial->Core()->m_Pos;
		for(int t=0;t<horizon;++t)
		{
			if(Clock::now()>=deadline)return false;
			auto *p=m_Sim.GetCharacterById(id);
			if(!p)return false;
			Write(in,avoid::At(plan,t));
			if(held!=bool(in.m_Hook))++hookEdges;
			held=in.m_Hook;
			p->OnDirectInput(&in);
			++m_Sim.m_GameTick;
			p->OnPredictedInput(&in);
			m_Sim.Tick();
			p=m_Sim.GetCharacterById(id);
			if(!p || Unsafe(*p) || p->Core()->HookedPlayer()>=0 ||
				m_Sim.m_AvoidTeleport || m_Sim.m_AvoidAmbiguous)
			{score=1e20f;return true;}
			const auto *k=p->Core();
			attached|=k->m_HookState==HOOK_GRABBED;
			const float yerr=std::abs(k->m_Pos.y-m_Goal.y);
			// Horizontal target follows the requested direction while the
			// saved vertical line remains fixed until a climb is selected.
			const float desiredX=travel?start.x+m_ManualDir*speed*(t+1):m_Goal.x;
			const float xerr=std::abs(k->m_Pos.x-desiredX);
			const float vxerr=std::abs(k->m_Vel.x-(travel?m_ManualDir*speed:0.f));
			const float tol=(float)g_Config.m_ClAvoidAirHoldTolerance;
			total+=std::max(0.f,yerr-tol)*(travel?0.9f:2.f)+xerr*0.35f+
				std::abs(k->m_Vel.y)*0.4f+vxerr*0.2f;
			if(!travel)
			{
				// Penalize momentum carrying us farther from the requested point.
				const vec2 offset=k->m_Pos-m_Goal;
				const float offsetLength=length(offset);
				if(offsetLength>tol)
					total+=std::max(0.f,dot(offset,k->m_Vel))/std::max(1.f,offsetLength);
			}
			if(t==horizon-1)
				total+=yerr*3.f+xerr*1.1f+std::abs(k->m_Vel.y)*2.f+vxerr;
			// Every remaining contribution is non-negative. Only prune
			// candidates which cannot beat a completed 14-tick trajectory.
			if(total+hookEdges*2.f>=bound){score=1e20f;return true;}
			if(!travel && t<7)total+=std::abs(k->m_Pos.y+k->m_Vel.y*2.f-m_Goal.y)*3.f;
			if(travel && m_ClimbDir && k->m_Pos.y>m_Goal.y+tol)
				total+=std::max(0.f,k->m_Vel.y)*1.5f;
		}
		score=total+(attached?0.f:12.f)+hookEdges*2.f;
		return true;
	}
public:
	// Keep the tee above a collidable frozen support. Each candidate uses
	// the same detached world, including the support's recoil and gravity.
	bool Balance(CGameWorld &world,int id,CNetObj_PlayerInput &in,bool enabled,
		CAiBudget *budget=nullptr,float frame=.016f)
	{
		if(!enabled || in.m_Direction || in.m_Jump || in.m_Hook || (in.m_Fire&1))return false;
		auto *self=world.GetCharacterById(id);
		if(!self || !world.Collision() || Unsafe(*self) || self->IsGrounded() || self->Core()->HookedPlayer()>=0)return false;
		const float size=CCharacterCore::PhysicalSize();
		int support=-1;
		float closest=size;
		for(int j=0;j<MAX_CLIENTS;++j)
		{
			auto *p=world.GetCharacterById(j);
			if(!p || j==id || !self->CanCollide(j) || (!p->m_FreezeTime && !p->Core()->m_DeepFrozen))continue;
			const auto d=p->GetPos()-self->GetPos();
			const float error=length(d-vec2(0,size));
			if(d.y>size*.6f && std::abs(d.x)<size*.8f && error<closest)
			{support=j;closest=error;}
		}
		if(support<0)return false;
		CAiBudget::Scope scope(budget,CAiBudget::Hold,world.GameTick(),frame);
		const auto end=std::min(scope.Deadline(),Clock::now()+std::chrono::microseconds(frame>.019f?320:600));
		auto *supportActor=world.GetCharacterById(support);
		const auto d=supportActor->GetPos()-self->GetPos();
		const float drift=d.x+2.f*(supportActor->Core()->m_Vel.x-self->Core()->m_Vel.x);
		const int side=drift<0?-1:1;
		float best=1e20f;
		auto selected=in;
		auto test=[&](int dir,int hookTicks,int aim){
			if(Clock::now()>=end)return;
			m_Sim.CopyWorldAvoid(&world);
			m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=id;
			m_Sim.m_WorldConfig.m_PredictEvents=false;
			m_Sim.m_WorldConfig.m_PredictTiles=m_Sim.m_WorldConfig.m_PredictDDRace=true;
			m_Sim.m_WorldConfig.m_PredictFreeze=1;
			auto step=in;
			if(hookTicks){step.m_TargetX=aim;step.m_TargetY=-400;}
			step.m_Hook=hookTicks>0;
			step.m_Direction=dir;
			const auto first=step;
			float cost=hookTicks?2.f+hookTicks*.25f:0.f;
			for(int t=0;t<10;++t)
			{
				if(Clock::now()>=end)return;
				auto *actor=m_Sim.GetCharacterById(id);
				if(!actor)return;
				if(t)step.m_Direction=0;
				if(t>=hookTicks)step.m_Hook=0;
				actor->OnDirectInput(&step);
				++m_Sim.m_GameTick;
				actor->OnPredictedInput(&step);
				m_Sim.Tick();
				actor=m_Sim.GetCharacterById(id);
				auto *base=m_Sim.GetCharacterById(support);
				if(!actor || !base || Unsafe(*actor) || actor->Core()->HookedPlayer()>=0 ||
					(!base->m_FreezeTime && !base->Core()->m_DeepFrozen) ||
					m_Sim.m_AvoidTeleport || m_Sim.m_AvoidAmbiguous)return;
				const auto offset=base->GetPos()-actor->GetPos();
				if(offset.y<size*.55f || std::abs(offset.x)>=size)return;
				cost+=std::abs(offset.x)+std::abs(offset.y-size)*.6f+
					length(actor->Core()->m_Vel-base->Core()->m_Vel);
				if(cost>=best)return;
			}
			best=cost;
			selected=first;
		};
		test(0,0,0);
		test(side,0,0);
		test(-side,0,0);
		// If a full ten-tick no-hook trace already averages less than
		// two units of relative error, leave the hook free and avoid
		// tracing three anchors. A moving support still gets a fresh test.
		if(best>=20.f && g_Config.m_ClAvoidAutoHook && g_Config.m_ClAvoidAutoAim)
		{
			for(int aim:{0,side*240,-side*240})
			{
				const vec2 ray=normalize(vec2(aim,-400));
				const auto pos=self->GetPos();
				const float reach=self->Core()->m_Tuning.m_HookLength;
				vec2 hit;
				if(reach<=42.f || world.Collision()->IntersectLineTeleHook(pos+ray*42.f,pos+ray*reach,&hit,nullptr)!=TILE_SOLID)continue;
				const int arrival=std::max(1,int(std::ceil((distance(hit,pos)-42.f)/std::max(1.f,float(self->Core()->m_Tuning.m_HookFireSpeed)))));
				test(0,arrival,aim);
				test(side,arrival+1,aim);
			}
		}
		if(best>=1e20f)return false;
		in=selected;
		return true;
	}
	void Reset(){m_Sim.Clear();m_Active=m_Valid=false;m_Id=m_Tick=-1;m_ManualDir=m_ClimbDir=0;m_ClimbUntilX=0.f;m_Status="HOLD OFF";}
	const char *Status()const{return m_Status;}
	vec2 Goal()const{return m_Goal;}
	bool Active()const{return m_Active;}
	bool Climbing()const{return m_ClimbDir!=0;}
	bool Apply(CGameWorld &world,int id,CNetObj_PlayerInput &in,bool enabled,bool eligible,int manualDir=0,CAiBudget *budget=nullptr,float frame=0.016f)
	{
		if(!enabled){if(m_Active)Reset();return false;}
		CAiBudget::Scope charge(budget,CAiBudget::Hold,world.GameTick(),frame);
		auto *p=world.GetCharacterById(id);
		if(!p || !world.Collision() || Unsafe(*p)){Reset();return false;}
		const auto *k=p->Core();
		if(!m_Active || m_Id!=id || world.GameTick()<m_Tick)
		{
			Reset();m_Active=true;m_Id=id;m_Goal=k->m_Pos;
		}
		if(!eligible){m_Valid=false;m_Tick=-1;m_Status="HOLD: paused";return false;}
		const int tick=world.GameTick();
		manualDir=std::clamp(manualDir,-1,1);
		if(!g_Config.m_ClAvoidAirHoldClimb && m_ClimbDir)
		{
			m_ClimbDir=0;
			m_Goal.y=k->m_Pos.y;
			m_Tick=-1;
		}
		if(tick==m_Tick && manualDir==m_ManualDir && m_SourcePos==k->m_Pos &&
			m_SourceVel==k->m_Vel && m_SourceHook==k->m_HookState &&
			m_SourceAnchor==k->m_HookPos && m_SourceDirection==k->m_HookDir &&
			m_SourceRopeTick==k->m_HookTick && m_SourceJump==k->m_Jumped &&
			k->HookedPlayer()<0 && k->m_AttachedPlayers.empty())
		{
			if(m_Valid)Write(in,m_Action);
			return m_Valid;
		}
		const auto pos=k->m_Pos;
		m_SourceAnchor=k->m_HookPos;m_SourceDirection=k->m_HookDir;
		m_SourceRopeTick=k->m_HookTick;m_SourceJump=k->m_Jumped;
		m_SourcePos=k->m_Pos;m_SourceVel=k->m_Vel;m_SourceHook=k->m_HookState;
		const int previousDir=m_ManualDir;
		m_ManualDir=manualDir;
		m_Tick=tick;m_Valid=false;
		if(manualDir)
		{
			m_Goal.x=pos.x+manualDir*48.f;
			if(m_ClimbDir && (m_ClimbDir!=manualDir ||
				(pos.x-m_ClimbUntilX)*m_ClimbDir>=0.f))m_ClimbDir=0;
			if(g_Config.m_ClAvoidAirHoldClimb && !m_ClimbDir)
			{
				float height=pos.y;
				if(ClimbGoal(*world.Collision(),pos,manualDir,height))
				{
					m_Goal.y=std::min(m_Goal.y,height);
					m_ClimbDir=manualDir;m_ClimbUntilX=pos.x+manualDir*96.f;
				}
			}
		}
		else if(previousDir)
		{
			// Releasing left/right captures a new horizontal hold point,
			// without recapturing the vertical line.
			m_Goal.x=pos.x;m_ClimbDir=0;
		}
		if(std::abs(pos.y-m_Goal.y)>384.f)
		{m_Status="HOLD: height out of reach";return false;}
		const auto deadline=std::min(charge.Deadline(),Clock::now()+std::chrono::microseconds(m_ClimbDir?2200:1500));
		const float reach=std::clamp((float)world.GetTuning(p->GetOverriddenTuneZone())->m_HookLength,0.f,1600.f);
		const float error=m_Goal.x-pos.x;
		const int steer=manualDir?manualDir:error-k->m_Vel.x*4.f>1.f?1:error-k->m_Vel.x*4.f<-1.f?-1:0;
		std::array<vec2,16> anchors{};
		int n=0;
		// Prefer a current terrain attachment. Never use players as anchors.
		const bool wall=k->m_HookState==HOOK_GRABBED && k->HookedPlayer()<0;
		if(wall && distance(k->m_HookPos,pos)>0.01f)anchors[n++]=k->m_HookPos-pos;
		else if(wall)anchors[n++]=vec2(0,-1);
		const float side=manualDir<0?-1.f:1.f;
		for(float angle:{0.f,side*0.35f,side*0.7f,side*1.05f,-side*0.35f,-side*0.7f,-side*1.05f,side*1.25f,-side*1.25f,side*0.17f,-side*0.17f,
			side*0.52f,-side*0.52f,side*0.87f,-side*0.87f})
		{
			if(n==(int)anchors.size() || Clock::now()>=deadline)break;
			const vec2 dir(std::sin(angle),-std::cos(angle));
			vec2 hit;
			const float start=CCharacterCore::PhysicalSize()*1.5f;
			if(reach<=start || world.Collision()->IntersectLineTeleHook(pos+dir*start,pos+dir*reach,&hit,nullptr)!=TILE_SOLID)continue;
			const vec2 aim=hit-pos;
			if(length(aim)<1.f)continue;
			bool duplicate=false;
			for(int i=0;i<n;++i)
				if(distance(anchors[i],aim)<4.f)duplicate=true;
			if(!duplicate)anchors[n++]=aim;
		}
		if(!n && !m_ClimbDir && k->m_HookState!=HOOK_FLYING){m_Status="HOLD: no anchor";return false;}
		float best=1e20f;
		constexpr int horizon=14;
		// Only skip an identical input stream on this snapshot. Compare
		// the complete horizon, including release and re-fire frames.
		std::array<avoid::Candidate,32> seen;
		int recorded=0;
		auto evaluate=[&](avoid::Candidate plan)
		{
			for(int i=0;i<recorded;++i)
			{
				if(!avoid::Same(plan.action,seen[i].action))continue;
				int t=0;
				while(t<horizon && avoid::Same(avoid::At(plan,t),avoid::At(seen[i],t)))++t;
				if(t==horizon)return true;
			}
			float score;
			if(!Trial(world,id,in,plan,horizon,deadline,score,best))return false;
			if(recorded<int(seen.size()))seen[recorded++]=plan;
			if(score<best){best=score;m_Action=avoid::At(plan,0);m_Valid=true;}
			return true;
		};
		// Screen each distinct anchor with forward motion before using
		// the remaining budget for pulse/brake/refire refinements.
		avoid::Action base{steer,0,0,in.m_TargetX,in.m_TargetY};
		evaluate({base});
		// Compare coasting and active braking before spending time on aim refinements.
		const int brake=k->m_Vel.x>0.5f?-1:k->m_Vel.x<-0.5f?1:0;
		if(steer)evaluate({{0,0,0,in.m_TargetX,in.m_TargetY}});
		if(brake && brake!=steer)evaluate({{brake,0,0,in.m_TargetX,in.m_TargetY}});
		// Compare a launch now and a deferred one on the same horizon.
		// During a coast the next move can still brake a fall.
		if(!manualDir && n && (k->m_HookState==HOOK_IDLE || g_Config.m_ClAvoidAirHoldRehook))
		{
			const int up=wall && n>1?1:0;
			const auto aim=normalize(anchors[up])*400.f;
			const float flight=std::max(1.f,float(k->m_Tuning.m_HookFireSpeed));
			const int arrive=std::max(1,int(std::ceil((length(anchors[up])-42.f)/flight)));
			for(int wait:{1,4})
			for(int drag:{0,1,2})
			{
				avoid::Candidate delayed{base};
				delayed.turn=1;
				delayed.refire=wait;
				delayed.aimX=(int)aim.x;
				delayed.aimY=(int)aim.y;
				delayed.detach=wait+arrive+drag;
				if(!evaluate(delayed))break;
			}
		}
		if(k->m_HookState==HOOK_FLYING)
		{
			avoid::Candidate flight{{steer,0,1,in.m_TargetX,in.m_TargetY}};
			evaluate(flight);
			if(!manualDir)for(int drop:{1,2,3,4}){flight.drop=drop;flight.turn=1;evaluate(flight);}
		}
		if(m_ClimbDir || (!m_Valid && !manualDir && !p->IsGrounded() && !(k->m_Jumped&3) &&
			k->m_Vel.y>=0.f && g_Config.m_ClAvoidAutoJump && g_Config.m_ClAvoidSmartDoubleJump))
		{
			avoid::Candidate jump{{steer,1,0,in.m_TargetX,in.m_TargetY}};
			jump.release=1;
			evaluate(jump);
		}
		// Only skip refinements after a complete rollout has bounded
		// the tracking cost. Search every angle on drift or obstruction.
		auto stable=[&]{
			return !manualDir && m_Valid && best<230.f &&
				std::abs(error)<14.f && std::abs(pos.y-m_Goal.y)<14.f &&
				std::abs(k->m_Vel.x)<4.f && std::abs(k->m_Vel.y)<5.f;
		};
		for(int i=0;i<n && Clock::now()<deadline;++i)
		{
			if(i>=1 && stable())break;
			if((wall && i>0) || k->m_HookState==HOOK_FLYING)break;
			const auto aim=normalize(anchors[i])*400.f;
			avoid::Candidate hold{{steer,0,1,(int)aim.x,(int)aim.y}};
			if(!manualDir && (wall || i<3))
			{
				// Start the pulse at contact, including the hook launch offset.
				const float flight=std::max(1.f,float(k->m_Tuning.m_HookFireSpeed));
				const int arrive=wall?1:std::max(1,int(std::ceil((length(anchors[i])-42.f)/flight)));
				for(int drag=0;drag<3;++drag)
				{
					auto pulse=hold;
					pulse.drop=arrive+drag;
					pulse.turn=1;
					if(!evaluate(pulse))break;
				}
			}
			if(!evaluate(hold))break;
			if(stable())break;
			if(!manualDir && (wall || i<3))
			{
				for(int duration:{1,3,5})
				{
					hold.turn=duration;
					hold.direction=0;
					hold.drop=duration+2;
					if(!evaluate(hold))break;
				}
			}
		}
		for(int i=0;i<n && !stable() && Clock::now()<deadline;++i)
		{
			const auto aim=normalize(anchors[i])*400.f;
			if(g_Config.m_ClAvoidAirHoldRehook && k->m_HookState!=HOOK_IDLE && (!wall || i>0))
			{
				avoid::Candidate rehook{{steer,0,0,(int)aim.x,(int)aim.y}};
				rehook.refire=2;rehook.aimX=(int)aim.x;rehook.aimY=(int)aim.y;
				if(!evaluate(rehook))break;
			}
			if((wall || k->m_HookState==HOOK_FLYING) && i>0)continue;
			for(int dir:{steer,0,-steer})
			{
				avoid::Candidate hold{{dir,0,1,(int)aim.x,(int)aim.y}};
				if(dir!=steer && !evaluate(hold))break;
				hold.drop=3;
				if(!evaluate(hold))break;
				hold.drop=6;
				if(!evaluate(hold))break;
				if(m_ClimbDir)
				{
					hold.action.jump=1;hold.release=1;hold.drop=51;
					if(!evaluate(hold))break;
				}
				if(!steer)break;
			}
		}
		// Retain the detached actors for CopyWorldAvoid. Reset clears them.
		m_Status=m_Valid?(m_ClimbDir?"HOLD: climb":manualDir?"HOLD: glide":"HOLD: stabilizing"):"HOLD: no safe plan";
		if(m_Valid)Write(in,m_Action);
		return m_Valid;
	}
};
