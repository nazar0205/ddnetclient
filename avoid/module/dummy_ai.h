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
	struct CombatPlan { Action first{},second{}; int split=51,kind=0; };
	CombatPlan m_Combat{};
	std::array<float,5> m_Learned{};
	int m_CombatTick=-1,m_ObserveTick=-1,m_LastFireTick=-1,m_ObserveId=-1;
	int m_ObservedKind=0,m_CombatPower=-1;
	float m_ObserveDistance=0.f;
	bool m_ObserveFrozen=false;
	enum Reaction { Observed, Evade, Counter };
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
	static vec2 Navigation(CCollision &map,vec2 start,vec2 goal)
	{
		constexpr int N=13,C=N/2;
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
		const int phase=tick>=plan.split?tick-plan.split:tick;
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
		in.m_Direction=reaction==Evade?-toward:toward;
		in.m_Jump=tick==0||tick==5;
		in.m_Hook=reaction==Counter && length(delta)<380.f;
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
		const Action &action,int horizon,float follow,int fire,Clock::time_point deadline,
		const CombatPlan *plan=nullptr,Reaction reaction=Observed,vec2 waypoint=vec2(0,0),bool navigation=false)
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
		float reward=0.f;
		int unsafe=0;
		bool hooked=false;
		for(int tick=0;tick<horizon;++tick)
		{
			if(Clock::now()>=deadline)return {};
			Action a=plan?At(*plan,tick):action;
			// Guardian retains the original action semantics.
			if(!plan && tick>2)a.jump=0;
			if(combat && target)React(*target,*self,reaction,tick);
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
			else if(combat)
			{
				score-=dist*(0.6f+aggression*0.7f);
				if(freezeIntel)
				{
					const float finalHazard=FreezeDistance(*m_Sim.Collision(),dest);
					score+=(initialHazard-finalHazard)*(3.f+3.f*aggression)-finalHazard;
				}
				if(navigation)score+=(distance(start,waypoint)-distance(pos,waypoint))*0.9f;
				score+=hooked?30.f:0.f;
				// Favor controllable positions, especially when aggression is low.
				score-=std::max(0.f,64.f-FreezeDistance(*m_Sim.Collision(),pos))*(1.4f-aggression*0.7f);
			}
			else
				score-=FreezeDistance(*m_Sim.Collision(),dest)*4.f+dist*0.8f-(hooked?35.f:0.f);
		}
		else score-=distance(pos,start)*2.f+length(self->Core()->m_Vel);
		score-=action.jump*2.f+action.hook*1.f+action.swing*2.f;
		return {score,true};
	}
CNetObj_PlayerInput CombatStep(CGameWorld &world,CCharacter &self,CCharacter *target,
		int ownerId,CNetObj_PlayerInput previous,float frame)
	{
		const int tick=world.GameTick(),id=self.GetCid(),targetId=target?target->GetCid():-1;
		const bool busy=frame>0.025f,adaptive=g_Config.m_ClAvoidDummyAdaptive;
		const int power=std::clamp(g_Config.m_ClAvoidDummyPower,0,2);
		const int interval=adaptive&&busy?3:power==2?1:2;
		const auto pos=self.GetPos();
		const vec2 delta=target?target->GetPos()-pos:vec2(0,-1);
		// Online, bounded session adaptation from observed progress only.
		// It is not a trained neural network and can be reset on disconnect.
		if(g_Config.m_ClAvoidDummyLearning && tick!=m_ObserveTick && target && targetId==m_ObserveId &&
			tick>=m_ObserveTick && tick-m_ObserveTick<=4)
		{
			const float dist=length(delta);
			const float gain=(m_ObserveDistance-dist)*2.f+(!m_ObserveFrozen&&Frozen(*target)?100.f:0.f);
			m_Learned[m_ObservedKind]=dummy_ai::Learn(m_Learned[m_ObservedKind],gain);
		}
		if(tick!=m_ObserveTick)
		{
			m_ObserveTick=tick;m_ObserveId=targetId;
			m_ObserveDistance=length(delta);m_ObserveFrozen=target&&Frozen(*target);
		}
		if(m_CombatTick<0 || tick<m_CombatTick || tick-m_CombatTick>=interval ||
			m_LastTarget!=targetId || m_LastMode!=dummy_ai::Aggressive || m_CombatPower!=power)
		{
			const int budget=std::clamp(g_Config.m_ClAvoidDummyBudget,500,6000);
			const auto start=Clock::now();
			const auto deadline=start+std::chrono::microseconds(adaptive&&busy?budget/2:budget);
			const auto seedDeadline=start+(deadline-start)*45/100;
			const int horizon=dummy_ai::CombatHorizon(g_Config.m_ClAvoidDummyCombatHorizon,power,busy,adaptive);
			const int shortH=std::min(horizon,power==0?6:8);
			const bool nav=target&&g_Config.m_ClAvoidDummyNavigation &&
				(world.Collision()->IntersectLine(pos,target->GetPos(),nullptr,nullptr) ||
				(length(delta)>0.01f && TileRisk(*world.Collision(),pos+normalize(delta)*48.f)));
			const vec2 waypoint=nav?Navigation(*world.Collision(),pos,target->GetPos()):pos;
			const vec2 route=nav?waypoint-pos:delta;
			const int toward=route.x>4.f?1:route.x<-4.f?-1:0;
			const vec2 lead=target?delta+target->Core()->m_Vel*std::clamp(length(delta)/80.f,0.f,8.f):vec2(0,-1);
			std::array<CombatPlan,48> candidates{};
			int n=0;
			auto add=[&](Action a,int kind,Action b=Action{},int split=51)
			{
				if(n<(int)candidates.size())candidates[n++]={a,b,split,kind};
			};
			const Action stop{0,0,0,false,lead};
			add(stop,0);
			if(target)
			{
				// Test useful attack and mobility families early, not only
				// after a long series of nearly identical neutral rollouts.
				add({toward,0,1,true,lead},1);
				add({toward,0,0,true,delta},2);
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
				if(m_LastTarget==targetId && m_LastMode==dummy_ai::Aggressive && m_CombatTick>=0)
				{
					const int age=std::max(0,tick-m_CombatTick);
					const Action first=At(m_Combat,age);
					add(first,m_Combat.kind,m_Combat.second,age<m_Combat.split?m_Combat.split-age:51);
				}
			}
			else
				add({self.Core()->m_Vel.x>1.f?-1:self.Core()->m_Vel.x<-1.f?1:0,0,0,false,lead},0);
			struct Ranked {int index=-1;float score=-1e30f;};
			std::array<Ranked,4> top{};
			const int seedLimit=power==0?8:power==1?16:24;
			int completed=0;
			for(int i=0;i<n && i<seedLimit;++i)
			{
				const auto &candidate=candidates[i];
				const auto result=Trial(world,id,targetId,ownerId,dummy_ai::Aggressive,false,candidate.first,
					shortH,0.f,previous.m_Fire,i==0?deadline:seedDeadline,&candidate,Observed,waypoint,nav);
				if(!result.complete)break;
				++completed;
				if(result.score<=-10000.f)continue;
				Ranked r{i,result.score+(g_Config.m_ClAvoidDummyLearning?m_Learned[candidate.kind]:0.f)};
				for(auto &slot:top)if(r.score>slot.score)std::swap(r,slot);
			}
			CombatPlan chosen=top[0].index>=0?candidates[top[0].index]:CombatPlan{};
			float best=-1e30f;
			int verified=0;
			std::array<bool,48> rejected{};
			// No mixing short and long scores. Only completed equal-horizon
			// reaction sets compete with one another.
			const bool predict=g_Config.m_ClAvoidDummyCombatPredict;
			const bool counter=g_Config.m_ClAvoidDummyCounter;
			for(int i=0;i<(power==0?2:power==1?3:4);++i)
			{
				if(top[i].index<0 || Clock::now()>=deadline)break;
				const auto &candidate=candidates[top[i].index];
				auto run=[&](Reaction r){return Trial(world,id,targetId,ownerId,dummy_ai::Aggressive,false,
					candidate.first,horizon,0.f,previous.m_Fire,deadline,&candidate,r,waypoint,nav);};
				const auto a=run(Observed);
				if(!a.complete)break;
				if(a.score<=-10000.f){rejected[top[i].index]=true;continue;}
				const auto b=predict?run(Evade):a;
				if(!b.complete)break;
				if(b.score<=-10000.f){rejected[top[i].index]=true;continue;}
				const auto c=counter?run(Counter):a;
				if(!c.complete)break;
				if(c.score<=-10000.f){rejected[top[i].index]=true;continue;}
				++verified;
				const float score=dummy_ai::RobustScore(a.score,b.score,c.score)+
					(g_Config.m_ClAvoidDummyLearning?m_Learned[candidate.kind]:0.f);
				if(score>best){best=score;chosen=candidate;}
			}
			// A rejected long result must never become the quick fallback.
			// Partial reaction sets are not evidence of long-horizon safety.
			if(!verified)
			{
				chosen=CombatPlan{};
				for(const auto &slot:top)
					if(slot.index>=0 && !rejected[slot.index]){chosen=candidates[slot.index];break;}
			}
			m_Sim.Clear();
			m_Combat=chosen;m_CombatTick=tick;m_CombatPower=power;
			m_LastTarget=targetId;m_LastMode=dummy_ai::Aggressive;
			m_ObservedKind=chosen.kind;
			m_Status=!target?"Guard":verified?"Attack: verified":completed?"Attack: quick/hold":"Attack: budget";
		}
		Action a=At(m_Combat,std::max(0,tick-m_CombatTick));
		if(!target){a.swing=false;a.hook=0;}
		if(self.Core()->HookedPlayer()==ownerId)a.hook=0;
		// Re-aim a planned hammer swing at current target position.
		if(target && a.swing && !a.hook)a.aim=target->GetPos()-pos;
		auto in=Input(world,self,target,a,previous.m_Fire,false,ownerId);
		if(tick==m_LastFireTick)in.m_Fire=previous.m_Fire;
		else if(in.m_Fire!=previous.m_Fire)m_LastFireTick=tick;
		return in;
	}
public:
	const char *Status()const{return m_Status;}
	bool Owned()const{return m_Owned;}
	void Reset(){m_Sim.Clear();m_LastTick=m_LastTarget=-1;m_LastMode=0;m_Action={};m_Status="Off";m_Owned=false;m_Combat={};m_Learned.fill(0.f);m_CombatTick=m_ObserveTick=m_LastFireTick=m_ObserveId=-1;m_CombatPower=-1;m_ObservedKind=0;m_ObserveDistance=0.f;m_ObserveFrozen=false;}
	static int Select(CGameWorld &world,int selfId,int ownerId,int mode,const std::array<bool,MAX_CLIENTS>&allowed,float range,int current=-1)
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
			const bool blocked=mode==dummy_ai::Aggressive && world.Collision()->IntersectLine(self->GetPos(),p->GetPos(),nullptr,nullptr);
			if(blocked && !g_Config.m_ClAvoidDummyNavigation)continue;
			float rank=d;
			if(mode==dummy_ai::Guardian && id==ownerId)rank-=range+1.f;
			if(mode==dummy_ai::Aggressive)
			{
				const auto future=p->GetPos()+p->Core()->m_Vel*4.f;
				const float closing=distance(self->GetPos()+self->Core()->m_Vel*4.f,future);
				const float hazard=g_Config.m_ClAvoidDummyFreezeIntel?
					std::min(FreezeDistance(*world.Collision(),p->GetPos()),FreezeDistance(*world.Collision(),future)):0.f;
				rank=dummy_ai::TargetRank(d,closing,hazard,blocked,id==current);
			}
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
		if(Frozen(*self))
		{
			if(m_CombatTick>=0 && m_LastMode==dummy_ai::Aggressive && g_Config.m_ClAvoidDummyLearning)
				m_Learned[m_ObservedKind]=dummy_ai::Learn(m_Learned[m_ObservedKind],-120.f);
			m_Status="Frozen";m_LastTick=m_CombatTick=m_ObserveTick=-1;
			return neutral;
		}
		const float range=g_Config.m_ClAvoidDummyRange;
		const float follow=g_Config.m_ClAvoidDummyFollow;
		int targetId=Select(world,selfId,ownerId,mode,allowed,range,m_LastMode==mode?m_LastTarget:-1);
		const bool rescue=mode==dummy_ai::Guardian && targetId>=0;
		if(mode==dummy_ai::Guardian && targetId<0)targetId=ownerId;
		auto *target=world.GetCharacterById(targetId);
		if(mode==dummy_ai::Aggressive)return CombatStep(world,*self,target,ownerId,previous,frame);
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
