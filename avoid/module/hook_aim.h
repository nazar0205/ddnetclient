#pragma once
#include "hook_aim_logic.h"
#include <array>
#include <bitset>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <game/client/prediction/entities/character.h>

class CHookAim
{
	static constexpr int MaxTicks=16, MaxRays=24;
	using Point=hook_aim::Point;
	struct Track { int id=-1; std::array<vec2,MaxTicks> pos{}; };
	bool m_Held=false, m_Latched=false;
	int m_Owner=-1,m_LastTick=-1,m_Target=-1;
	vec2 m_Aim=vec2(0,-1);
	static Point P(vec2 v){return {v.x,v.y};}
	static vec2 V(Point p){return vec2(p.x,p.y);}
	static bool Hookable(CGameWorld &world,CCharacter *local,CCharacter *p)
	{
		return p && p!=local && (local->Core()->m_Super || p->Core()->m_Super ||
			(world.Teams()->CanCollide(p->GetCid(),local->GetCid()) &&
			!local->Core()->m_Solo && !p->Core()->m_Solo));
	}
	static void Predict(CGameWorld &world,CCharacter &p,Track &track,int ticks,bool enabled)
	{
		const auto *core=p.Core();
		const auto &t=*world.GetTuning(p.GetOverriddenTuneZone());
		auto pos=p.GetPos(), vel=core->m_Vel;
		track.id=p.GetCid();
		for(int i=0;i<ticks;++i)
		{
			track.pos[i]=pos;
			if(!enabled || i+1==ticks) continue;
			const bool ground=world.Collision()->IsOnGround(pos,CCharacterCore::PhysicalSize());
			const int direction=(p.m_FreezeTime || core->m_LiveFrozen || core->m_DeepFrozen)?0:core->m_Direction;
			vel.y+=(float)t.m_Gravity;
			vel.x=hook_aim::Accelerate(vel.x,ground?(float)t.m_GroundControlAccel:(float)t.m_AirControlAccel,
				ground?(float)t.m_GroundControlSpeed:(float)t.m_AirControlSpeed,direction,
				ground?(float)t.m_GroundFriction:(float)t.m_AirFriction);
			// Bound work for extreme speedups; do not model an unbounded MoveBox.
			if(length(vel)>128.f) vel=normalize(vel)*128.f;
			const float ramp=VelocityRamp(length(vel)*50.f,t.m_VelrampStart,t.m_VelrampRange,t.m_VelrampCurvature);
			vel.x*=ramp;
			world.Collision()->MoveBox(&pos,&vel,CCharacterCore::PhysicalSizeVec2(),
				vec2(t.m_GroundElasticityX,t.m_GroundElasticityY));
			if(ramp>0.00001f) vel.x/=ramp;
			// DDNet quantizes each deferred movement before the next flight segment.
			pos=vec2(std::round(pos.x),std::round(pos.y));
			vel=vec2(std::round(vel.x*256.f),std::round(vel.y*256.f))/256.f;
		}
	}
	static int Trace(CGameWorld &world,const std::array<Track,MAX_CLIENTS> &tracks,int count,
		const Track &self,vec2 dir,float reach,float speed,int ticks)
	{
		using namespace hook_aim;
		vec2 start=self.pos[0]+dir*(CCharacterCore::PhysicalSize()*1.5f);
		for(int tick=0;tick<ticks;++tick)
		{
			vec2 end=start+dir*speed;
			const auto base=self.pos[tick];
			const bool limit=distance(base,end)>reach;
			if(limit) end=base+normalize(end-base)*reach;
			const int tile=world.Collision()->IntersectLineTeleHook(start,end,&end,nullptr);
			int best=-1;
			float closest=1e30f;
			for(int i=0;i<count;++i)
			{
				const auto &tr=tracks[i];
				const auto pos=tr.pos[tick];
				if(!Hit(P(start),P(end),P(pos),CCharacterCore::PhysicalSize()+2.f)) continue;
				const float dist=Len2(P(pos-start));
				if(dist<closest){closest=dist;best=tr.id;}
			}
			if(best>=0) return best;
			if(tile || limit) return -1; // no speculative teleport routes
			start=vec2(std::round(end.x),std::round(end.y));
			if(!tick)dir=vec2(std::round(dir.x*256.f),std::round(dir.y*256.f))/256.f;
		}
		return -1;
	}
public:
	void Reset(){m_Held=m_Latched=false;m_Owner=m_LastTick=m_Target=-1;}
	bool Apply(CGameWorld &world,int id,CNetObj_PlayerInput &in,bool eligible,bool manualHook)
	{
		// Held input can survive a snapshot correction or a slot change.
		// It must never replay the previous character's latched direction.
		if(id!=m_Owner || world.GameTick()<m_LastTick)m_Latched=false;
		m_Owner=id;m_LastTick=world.GameTick();
		const bool pressed=manualHook&&!m_Held;
		m_Held=manualHook;
		if(!manualHook || !eligible){m_Latched=false;return false;}
		auto *local=world.GetCharacterById(id);
		if(!local || local->Core()->m_HookState!=HOOK_IDLE ||
			local->Core()->m_HookHitDisabled || local->m_FreezeTime || local->Core()->m_LiveFrozen ||
			local->Core()->m_DeepFrozen){m_Latched=false;return false;}
		if(!pressed)
		{
			if(!m_Latched || !Hookable(world,local,world.GetCharacterById(m_Target)))
			{
				m_Latched=false;
				return false;
			}
			in.m_TargetX=(int)m_Aim.x;in.m_TargetY=(int)m_Aim.y;
			return true;
		}
		m_Latched=false;
		const auto &t=*world.GetTuning(local->GetOverriddenTuneZone());
		const float reach=t.m_HookLength,speed=t.m_HookFireSpeed;
		if(!t.m_PlayerHooking || speed<1.f || reach<1.f) return false;
		const int ticks=std::clamp((int)std::ceil(reach/speed)+2,1,MaxTicks);
		const bool predict=g_Config.m_ClAvoidHookAimPredict;
		const int fov=g_Config.m_ClAvoidHookAimFov;
		using namespace hook_aim;
		const Point manual=Unit({(float)in.m_TargetX,(float)in.m_TargetY});
		const float cutoff=CosHalf(fov);
		Track self;
		Predict(world,*local,self,ticks,predict);
		std::array<Track,MAX_CLIENTS> tracks;
		int count=0;
		const float radius=CCharacterCore::PhysicalSize()+2.f;
		for(int i=0;i<MAX_CLIENTS;++i)
		{
			auto *p=world.GetCharacterById(i);
			if(!Hookable(world,local,p))continue;
			const float maxReach=reach+radius+(predict?128.f*ticks:0.f);
			if(Len2(P(p->GetPos()-local->GetPos()))>maxReach*maxReach)continue;
			Predict(world,*p,tracks[count++],ticks,predict);
		}
		// Only build and sort alternate rays if the original shot would miss.
		if(!count || Trace(world,tracks,count,self,V(manual),reach,speed,ticks)>=0)return false;
		struct Candidate { Point aim{}; float score=-2.f; float dist=0; std::bitset<MAX_CLIENTS> targets{}; };
		std::array<Candidate,MaxRays> candidates{};
		int n=0;
		for(int i=0;i<count;++i)
		{
			const auto &tr=tracks[i];
			for(int tick=0;tick<ticks;++tick)
			{
				const Point delta=P(tr.pos[tick]-self.pos[0]);
				const float d2=Len2(delta);
				const float near=std::max(0.f,CCharacterCore::PhysicalSize()*1.5f+tick*speed-radius);
				const float far=std::min(reach,CCharacterCore::PhysicalSize()*1.5f+(tick+1)*speed)+radius;
				// On the last segment the reach is clipped from the moving hook base.
				const float drift=distance(self.pos[tick],self.pos[0]);
				if(d2<near*near || d2>(far+drift)*(far+drift) || d2<0.0001f) continue;
				const Point dir=Unit(delta);
				const Point wire=Wire(dir);
				const float score=Dot(manual,Unit(wire));
				if(fov<360 && score<cutoff-1e-6f)continue;
				int at=0;
				while(at<n && (candidates[at].score>score ||
					(candidates[at].score==score && candidates[at].dist<=d2)))++at;
				// Identical wire angles can lead to different eligible tees.
				// Keep every proposer so a nearer one can be the first contact.
				int duplicate=0;
				while(duplicate<n && (candidates[duplicate].aim.x!=wire.x || candidates[duplicate].aim.y!=wire.y))
					++duplicate;
				if(duplicate<n)
				{
					candidates[duplicate].targets.set(tr.id);
					continue;
				}
				if(at>=MaxRays)continue;
				n=std::min(n+1,MaxRays);
				for(int j=n-1;j>at;--j)candidates[j]=candidates[j-1];
				candidates[at]={wire,score,d2,{}};
				candidates[at].targets.set(tr.id);
			}
		}
		for(int i=0;i<n;++i)
		{
			const auto &c=candidates[i];
			const int hit=Trace(world,tracks,count,self,V(Unit(c.aim)),reach,speed,ticks);
			if(hit<0 || !c.targets.test(hit))continue;
			m_Aim=V(c.aim);m_Latched=true;m_Target=hit;
			in.m_TargetX=(int)m_Aim.x;in.m_TargetY=(int)m_Aim.y;
			return true;
		}
		// A corner can hide the center while leaving one side reachable.
		// Try at most eight additional rays. Enforce the manual cone and
		// the same first-contact check used for direct shots.
		for(int i=0;i<std::min(n,4);++i)
		{
			const auto &c=candidates[i];
			const auto dir=Unit(c.aim);
			const int near=dir.x*manual.y-dir.y*manual.x>=0?1:-1;
			for(int side:{near,-near})
			{
				const Point wire=Flank(dir,std::sqrt(c.dist),radius,side);
				if(fov<360 && Dot(manual,Unit(wire))<cutoff-1e-6f)continue;
				const int hit=Trace(world,tracks,count,self,V(Unit(wire)),reach,speed,ticks);
				if(hit<0 || !c.targets.test(hit))continue;
				m_Aim=V(wire);m_Latched=true;m_Target=hit;
				in.m_TargetX=(int)m_Aim.x;in.m_TargetY=(int)m_Aim.y;
				return true;
			}
		}
		return false;
	}
	static void Render(IGraphics *g,CGameWorld &world,int id,vec2 mouse)
	{
		if(!g_Config.m_ClAvoidHookAim || !g_Config.m_ClAvoidHookAimDraw)return;
		auto *local=world.GetCharacterById(id);
		if(!local)return;
		const auto pos=local->GetPos();
		const float reach=world.GetTuning(local->GetOverriddenTuneZone())->m_HookLength;
		const int fov=std::clamp(g_Config.m_ClAvoidHookAimFov,1,360);
		const float a=std::atan2(mouse.y,mouse.x),half=fov*hook_aim::Pi/360.f;
		const int steps=std::max(2,(fov+9)/10);
		std::array<IGraphics::CLineItem,38> lines{};
		auto edge=[&](float angle){return pos+vec2(std::cos(angle),std::sin(angle))*reach;};
		int n=0;
		auto last=edge(a-half);
		if(fov<360)lines[n++]=IGraphics::CLineItem(pos.x,pos.y,last.x,last.y);
		for(int i=1;i<=steps;++i)
		{
			const auto next=edge(a-half+2.f*half*i/steps);
			lines[n++]=IGraphics::CLineItem(last.x,last.y,next.x,next.y);last=next;
		}
		if(fov<360)lines[n++]=IGraphics::CLineItem(pos.x,pos.y,last.x,last.y);
		g->TextureClear();g->LinesBegin();g->SetColor(0.1f,0.9f,0.5f,0.55f);
		g->LinesDraw(lines.data(),n);g->LinesEnd();
	}
};
