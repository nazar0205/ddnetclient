#pragma once
#include "dummy_logic.h"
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
	struct Action { int dir=0,jump=0,hook=0; bool swing=false; vec2 aim=vec2(0,-1); };
	struct Evaluation { float score=-1e30f; bool complete=false; };
	CGameWorld m_Sim;
	int m_LastTick=-1,m_LastTarget=-1,m_LastMode=0;
	Action m_Action{};
	const char *m_Status="Off";
	bool m_Owned=false,m_LastRescue=false;
	static bool Frozen(const CCharacter &p)
	{
		const auto *k=p.Core();
		return p.m_FreezeTime!=0 || k->m_DeepFrozen || k->m_LiveFrozen || k->m_IsInFreeze;
	}
	static bool FreezeTile(int t){return t==TILE_FREEZE || t==TILE_DFREEZE || t==TILE_LFREEZE;}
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
	static float FreezeDistance(CCollision &map,vec2 p)
	{
		const int w=map.GetWidth(),h=map.GetHeight();
		const int cx=(int)(p.x/32),cy=(int)(p.y/32);
		float best=192.f*192.f;
		for(int y=std::max(0,cy-5);y<=std::min(h-1,cy+5);++y)
		for(int x=std::max(0,cx-5);x<=std::min(w-1,cx+5);++x)
		{
			const int idx=y*w+x;
			if(!FreezeTile(map.GetTileIndex(idx))&&!FreezeTile(map.GetFrontTileIndex(idx)))continue;
			const vec2 d=map.GetPos(idx)-p;
			best=std::min(best,dot(d,d));
		}
		return std::sqrt(best);
	}
	static bool CanSwing(CGameWorld &world,CCharacter &self,CCharacter &target,vec2 aim,bool guardian,int ownerId)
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
			if(!p || p==&self || p==&target || !self.CanCollide(i) || (!guardian && i!=ownerId))continue;
			const auto d=p->GetPos()-origin;
			if(avoid_hammer::Hits(wire,d.x,d.y,radius,p->GetProximityRadius()))return false;
		}
		return true;
	}
	static CNetObj_PlayerInput Input(CGameWorld &world,CCharacter &self,CCharacter *target,
		const Action &a,int fire,bool guardian,int ownerId)
	{
		CNetObj_PlayerInput in{};
		in.m_PlayerFlags=PLAYERFLAG_PLAYING;
		in.m_Direction=a.dir;in.m_Jump=a.jump;in.m_Hook=a.hook;
		in.m_WantedWeapon=WEAPON_HAMMER+1;
		const auto aim=avoid_hammer::Toward(a.aim.x,a.aim.y);
		in.m_TargetX=aim.x;in.m_TargetY=aim.y;
		const bool swing=a.swing && target && !Frozen(self) &&
			(Frozen(*target)==guardian) && CanSwing(world,self,*target,a.aim,guardian,ownerId);
		in.m_Fire=dummy_ai::Fire(fire,swing,INPUT_STATE_MASK);
		return in;
	}
	Evaluation Trial(CGameWorld &source,int selfId,int targetId,int ownerId,int mode,bool rescue,
		const Action &action,int horizon,float follow,int fire,Clock::time_point deadline)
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
		const bool initialFrozen=target&&Frozen(*target);
		float reward=0.f;
		int unsafe=0;
		bool hooked=false;
		for(int tick=0;tick<horizon;++tick)
		{
			if(Clock::now()>=deadline)return {};
			Action a=action;
			// A jump is an edge; the rest of the rollout holds its movement.
			if(tick>2)a.jump=0;
			if(tick>0 && a.swing && target)a.aim=target->GetPos()-self->GetPos();
			const int currentFire=tick==0?fire:self->AvoidFire();
			auto in=Input(m_Sim,*self,target,a,currentFire,guardian,ownerId);
			self->OnDirectInput(&in);
			++m_Sim.m_GameTick;
			self->OnPredictedInput(&in);
			m_Sim.Tick();
			self=m_Sim.GetCharacterById(selfId);
			target=m_Sim.GetCharacterById(targetId);
			if(!self)return {-20000.f,true};
			const int held=self->Core()->HookedPlayer();
			if(held>=0 && ((guardian && (!rescue || held!=targetId)) || (!guardian && held==ownerId)))
				return {-18000.f,true};
			hooked|=held>=0 && held==targetId;
			if(Frozen(*self)||self->GameLayerClipped(self->GetPos())||TileRisk(*m_Sim.Collision(),self->GetPos()))++unsafe;
			if(unsafe>=2)return {-12000.f-100.f*(horizon-tick),true};
			if(target && !guardian && Frozen(*target) && !initialFrozen)reward=std::max(reward,3000.f+20.f*(horizon-tick));
			if(target && guardian && rescue && !Frozen(*target) && !TileRisk(*m_Sim.Collision(),target->GetPos()))reward=std::max(reward,4000.f+20.f*(horizon-tick));
		}
		if(m_Sim.m_AvoidAmbiguous)return {-15000.f,true};
		float score=reward-unsafe*5000.f;
		const auto pos=self->GetPos();
		if(target)
		{
			const auto dest=target->GetPos();
			const float dist=distance(pos,dest);
			if(guardian && !rescue)
				score-=std::abs(dist-follow)*2.f+length(self->Core()->m_Vel)*2.f;
			else if(guardian)
				score+=FreezeDistance(*m_Sim.Collision(),dest)*5.f-dist*0.7f+(hooked?40.f:0.f);
			else
				score-=FreezeDistance(*m_Sim.Collision(),dest)*4.f+dist*0.8f-(hooked?35.f:0.f);
		}
		else score-=distance(pos,start)*2.f+length(self->Core()->m_Vel);
		score-=action.jump*2.f+action.hook*1.f+action.swing*2.f;
		return {score,true};
	}
public:
	const char *Status()const{return m_Status;}
	bool Owned()const{return m_Owned;}
	void Reset(){m_Sim.Clear();m_LastTick=m_LastTarget=-1;m_LastMode=0;m_Action={};m_Status="Off";m_Owned=false;}
	static int Select(CGameWorld &world,int selfId,int ownerId,int mode,const std::array<bool,MAX_CLIENTS>&allowed,float range)
	{
		auto *self=world.GetCharacterById(selfId);
		if(!self)return -1;
		int best=-1;
		float score=1e30f;
		for(int id=0;id<MAX_CLIENTS;++id)
		{
			auto *p=world.GetCharacterById(id);
			if(!p || !self->CanCollide(id) || !dummy_ai::Eligible(mode,id,ownerId,selfId,allowed[id],Frozen(*p)))continue;
			const float d=distance(self->GetPos(),p->GetPos());
			if(d>range)continue;
			if(mode==dummy_ai::Aggressive && world.Collision()->IntersectLine(self->GetPos(),p->GetPos(),nullptr,nullptr))continue;
			float rank=d;
			if(mode==dummy_ai::Guardian && id==ownerId)rank-=range+1.f;
			if(mode==dummy_ai::Aggressive)rank+=FreezeDistance(*world.Collision(),p->GetPos())*0.45f;
			if(rank<score){score=rank;best=id;}
		}
		return best;
	}
	CNetObj_PlayerInput Step(CGameWorld &world,int selfId,int ownerId,int mode,
		const std::array<bool,MAX_CLIENTS>&allowed,CNetObj_PlayerInput previous,float frame)
	{
		m_Owned=true;
		CNetObj_PlayerInput neutral{};
		neutral.m_PlayerFlags=PLAYERFLAG_PLAYING;neutral.m_TargetY=-1;
		neutral.m_Fire=dummy_ai::Fire(previous.m_Fire,false,INPUT_STATE_MASK);
		auto *self=world.GetCharacterById(selfId);
		if(!self || !world.GetCharacterById(ownerId) || !world.Collision() || mode==dummy_ai::Off){m_Status="Waiting";return neutral;}
		if(Frozen(*self)){m_Status="Frozen";m_LastTick=-1;return neutral;}
		const float range=g_Config.m_ClAvoidDummyRange;
		const float follow=g_Config.m_ClAvoidDummyFollow;
		int targetId=Select(world,selfId,ownerId,mode,allowed,range);
		const bool rescue=mode==dummy_ai::Guardian && targetId>=0;
		if(mode==dummy_ai::Guardian && targetId<0)targetId=ownerId;
		auto *target=world.GetCharacterById(targetId);
		m_Status=target?(rescue?"Rescue":mode==dummy_ai::Guardian?"Follow":"Attack"):"Guard";
		const int tick=world.GameTick();
		const bool replan=m_LastTick<0 || tick<m_LastTick || tick-m_LastTick>=3 ||
			m_LastTarget!=targetId || m_LastMode!=mode || m_LastRescue!=rescue;
		if(replan)
		{
			const int horizon=std::clamp(g_Config.m_ClAvoidDummyHorizon,6,24);
			const int budget=std::clamp(g_Config.m_ClAvoidDummyBudget,500,6000);
			const auto deadline=Clock::now()+std::chrono::microseconds(frame>0.025f?budget/2:budget);
			const auto pos=self->GetPos();
			const auto vel=self->Core()->m_Vel;
			const auto delta=target?target->GetPos()-pos:vec2(0,0);
			const int toward=delta.x>0?1:-1;
			const int desired=target?(mode==dummy_ai::Guardian&&!rescue?dummy_ai::FollowDirection(delta.x,vel.x,follow):toward):(std::abs(vel.x)>1.f?(vel.x>0?-1:1):0);
			const bool engage=target&&(rescue||mode==dummy_ai::Aggressive);
			const vec2 lead=target?delta+target->Core()->m_Vel*std::clamp(length(delta)/80.f,0.f,5.f):vec2(0,-1);
			std::array<Action,32> candidates{};
			int n=0;
			auto add=[&](int dir,int jump,int hook,bool swing,vec2 aim)
			{
				if(n<(int)candidates.size())candidates[n++]={dir,jump,hook,swing,aim};
			};
			add(0,0,0,false,lead);
			add(desired,0,0,false,lead);
			add(desired,1,0,false,lead);
			add(-desired,0,0,false,lead);
			if(engage)
			{
				add(desired,0,1,false,lead);
				add(-toward,0,1,false,lead);
				add(0,0,0,true,delta);
				add(desired,0,0,true,delta);
				add(-toward,1,0,true,delta);
				for(int dir:{-1,0,1})
				{
					add(dir,1,1,false,lead);
					add(dir,0,1,false,delta);
				}
			}
			// Non-combat mobility hooks aim at map geometry, not players.
			for(int dir:{desired,-desired})
			{
				add(dir,1,0,false,lead);
				add(dir,1,1,false,vec2(dir*0.7f,-1.f));
				add(dir,0,1,false,vec2(dir*0.7f,-1.f));
			}
			Action chosen=candidates[0];
			float best=-1e30f;
			for(int i=0;i<n;++i)
			{
				const auto result=Trial(world,selfId,targetId,ownerId,mode,rescue,candidates[i],
					horizon,follow,previous.m_Fire,deadline);
				if(!result.complete)break;
				if(result.score>best){best=result.score;chosen=candidates[i];}
			}
			m_Sim.Clear();
			// No completed safe rollout: stop, rather than take an unverified action.
			m_Action=best>-10000.f?chosen:Action{};
			m_LastTick=tick;m_LastTarget=targetId;m_LastMode=mode;m_LastRescue=rescue;
		}
		Action a=m_Action;
		// Never carry attack intent across rescue completion or target changes.
		if(!target || (mode==dummy_ai::Guardian && !rescue))a.swing=false;
		if(mode==dummy_ai::Guardian && self->Core()->HookedPlayer()>=0 &&
			(!rescue || self->Core()->HookedPlayer()!=targetId))a.hook=0;
		if(mode==dummy_ai::Aggressive && self->Core()->HookedPlayer()==ownerId)a.hook=0;
		if(tick>m_LastTick+1)a.jump=0;
		return Input(world,*self,target,a,previous.m_Fire,mode==dummy_ai::Guardian,ownerId);
	}
};
