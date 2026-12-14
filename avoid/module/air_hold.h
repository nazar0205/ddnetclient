#pragma once
#include "avoid_search.h"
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
	int m_Id=-1,m_Tick=-1;
	avoid::Action m_Action{};
	bool m_Active=false,m_Valid=false;
	const char *m_Status="HOLD OFF";
	static bool Unsafe(CCharacter &p)
	{
		const auto *k=p.Core();
		if(p.m_FreezeTime || k->m_DeepFrozen || k->m_LiveFrozen || k->m_IsInFreeze ||
			p.GameLayerClipped(k->m_Pos))return true;
		for(float x:{-9.f,9.f})for(float y:{-9.f,9.f})
		{
			const int idx=p.Collision()->GetPureMapIndex(k->m_Pos+vec2(x,y));
			for(int tile:{p.Collision()->GetTileIndex(idx),p.Collision()->GetFrontTileIndex(idx)})
				if(tile==TILE_FREEZE||tile==TILE_DFREEZE||tile==TILE_LFREEZE||tile==TILE_DEATH)return true;
		}
		return false;
	}
	static void Write(CNetObj_PlayerInput &in,avoid::Action a)
	{
		in.m_Direction=a.dir;in.m_Jump=a.jump;in.m_Hook=a.hook;
		in.m_TargetX=a.x;in.m_TargetY=a.y;
	}
	bool Trial(CGameWorld &world,int id,CNetObj_PlayerInput in,const avoid::Candidate &plan,
		int horizon,Clock::time_point deadline,float &score)
	{
		if(Clock::now()>=deadline)return false;
		m_Sim.CopyWorldAvoid(&world);
		m_Sim.m_LocalClientId=m_Sim.m_AvoidTargetId=id;
		auto &cfg=m_Sim.m_WorldConfig;
		cfg.m_PredictEvents=false;
		cfg.m_PredictTiles=cfg.m_PredictDDRace=true;
		cfg.m_PredictFreeze=1;
		float total=0.f;
		bool attached=false;
		for(int t=0;t<horizon;++t)
		{
			if(Clock::now()>=deadline)return false;
			auto *p=m_Sim.GetCharacterById(id);
			if(!p)return false;
			Write(in,avoid::At(plan,t));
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
			const float error=distance(k->m_Pos,m_Goal);
			total+=std::max(0.f,error-g_Config.m_ClAvoidAirHoldTolerance)*0.45f+
				length(k->m_Vel)*0.25f;
			if(t==horizon-1)
				total+=error*2.f+length(k->m_Vel)*3.f;
		}
		score=total+(attached?0.f:12.f);
		return true;
	}
public:
	void Reset(){m_Sim.Clear();m_Active=m_Valid=false;m_Id=m_Tick=-1;m_Status="HOLD OFF";}
	const char *Status()const{return m_Status;}
	bool Apply(CGameWorld &world,int id,CNetObj_PlayerInput &in,bool enabled,bool eligible)
	{
		if(!enabled){if(m_Active)Reset();return false;}
		auto *p=world.GetCharacterById(id);
		if(!p || !world.Collision() || Unsafe(*p)){Reset();return false;}
		const auto *k=p->Core();
		if(!m_Active || m_Id!=id || world.GameTick()<m_Tick)
		{
			Reset();m_Active=true;m_Id=id;m_Goal=k->m_Pos;
		}
		if(!eligible){m_Valid=false;m_Tick=-1;m_Status="HOLD: paused";return false;}
		if(distance(k->m_Pos,m_Goal)>384.f){m_Valid=false;m_Status="HOLD: out of reach";return false;}
		const int tick=world.GameTick();
		if(tick==m_Tick)
		{
			if(m_Valid)Write(in,m_Action);
			return m_Valid;
		}
		m_Tick=tick;m_Valid=false;
		const auto deadline=Clock::now()+std::chrono::microseconds(2500);
		const float reach=std::clamp((float)world.GetTuning(p->GetOverriddenTuneZone())->m_HookLength,0.f,1600.f);
		const auto pos=k->m_Pos;
		const float error=m_Goal.x-pos.x;
		const int steer=error-k->m_Vel.x*4.f>1.f?1:error-k->m_Vel.x*4.f<-1.f?-1:0;
		std::array<vec2,5> anchors{};
		int n=0;
		// Prefer a current terrain attachment. Never use players as anchors.
		const bool wall=k->m_HookState==HOOK_GRABBED && k->HookedPlayer()<0;
		if(wall)anchors[n++]=k->m_HookPos-pos;
		for(float angle:{0.f,-0.25f,0.25f,-0.55f,0.55f,-0.9f,0.9f})
		{
			if(n==(int)anchors.size() || Clock::now()>=deadline)break;
			const vec2 dir(std::sin(angle),-std::cos(angle));
			vec2 hit;
			const float start=CCharacterCore::PhysicalSize()*1.5f;
			if(reach<=start || world.Collision()->IntersectLineTeleHook(pos+dir*start,pos+dir*reach,&hit,nullptr)!=TILE_SOLID)continue;
			const vec2 aim=hit-pos;
			if(length(aim)<1.f)continue;
			anchors[n++]=aim;
		}
		if(!n){m_Status="HOLD: no anchor";return false;}
		float best=1e20f;
		constexpr int horizon=12;
		auto evaluate=[&](avoid::Candidate plan)
		{
			float score;
			if(!Trial(world,id,in,plan,horizon,deadline,score))return false;
			if(score<best){best=score;m_Action=avoid::At(plan,0);m_Valid=true;}
			return true;
		};
		// Evaluate release and braking before exploring timed hook pulses.
		avoid::Action base{steer,0,0,in.m_TargetX,in.m_TargetY};
		evaluate({base});
		for(int i=0;i<n && Clock::now()<deadline;++i)
		{
			const auto aim=normalize(anchors[i])*400.f;
			for(int dir:{steer,0,-steer})
			{
				avoid::Candidate hold{{dir,0,1,(int)aim.x,(int)aim.y}};
				if(!evaluate(hold))break;
				// Release partway through a rollout to counter upward pull.
				hold.drop=3;
				if(!evaluate(hold))break;
				if(!wall && k->m_HookState!=HOOK_IDLE && g_Config.m_ClAvoidAirHoldRehook)
				{
					hold.action.hook=0;hold.drop=51;hold.refire=2;
					hold.aimX=(int)aim.x;hold.aimY=(int)aim.y;
					if(!evaluate(hold))break;
				}
			}
		}
		m_Sim.Clear();
		m_Status=m_Valid?"HOLD: stabilizing":"HOLD: no safe plan";
		if(m_Valid)Write(in,m_Action);
		return m_Valid;
	}
};
