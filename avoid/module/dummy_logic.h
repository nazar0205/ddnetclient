#pragma once
#include <algorithm>
#include <cstring>
#include <cmath>
#include <array>

namespace dummy_ai
{
enum Mode { Off=0, Aggressive=1, Guardian=2, Hybrid=3 };
// Estimate input lag from the actor's own observed packets. Repeated
// inputs do not identify a delay. Keep a previously confirmed match
// through an identical run, but never invent a longer queue from it.
template<class Packet>
struct InputHistory
{
	static constexpr int Capacity=12;
	std::array<Packet,Capacity> packets{};
	int last=-1, count=0, lag=0, evidence=0, observed=-1, silent=0;
	int confirmed=0,shift=-1;
	static bool Equal(const Packet &a,const Packet &b)
	{
		return a.m_Direction==b.m_Direction && a.m_Jump==b.m_Jump &&
			a.m_Hook==b.m_Hook && a.m_TargetX==b.m_TargetX &&
			a.m_TargetY==b.m_TargetY && a.m_Fire==b.m_Fire;
	}
	void Record(int tick,const Packet &cmd)
	{
		if(tick<0)return;
		if(last!=tick)
		{
			if(tick!=last+1)*this={};
			count=std::min(count+1,Capacity);
		}
		packets[tick%Capacity]=cmd;
		last=tick;
	}
	const Packet &Behind(int n) const {return packets[(last-n)%Capacity];}
	// A replacement callback has already recorded the current tick.
	// Replay only the older, in-flight packets in the same order.
	const Packet &Pending(int tick,int n) const {return Behind(n+(last==tick));}
	int Delay()const{return evidence>=2?lag:0;}
	// During startup the unanswered prefix is only a lower bound.
	// Use it for a reversible pursuit, never to authorize a rescue hit.
	int PursuitDelay()const{return Delay()?Delay():(silent<=8?silent:0);}
	// A skipped or repeated input can invalidate a braking line even
	// when the next two packets agree on a new delay. Give the recovery
	// controller a full braking window before restarting the pursuit.
	bool Settling(int tick)const{return shift>=0 && tick>=shift && tick-shift<32;}
	void Observe(int tick,const Packet &actual)
	{
		if(observed==tick)return;
		if(last<0 || tick!=last+1){*this={};return;}
		observed=tick;
		Match(actual);
		if(confirmed && lag!=confirmed)shift=tick;
		if(Delay() || (lag==0 && Equal(actual,Behind(0))))confirmed=Delay();
	}
private:
	void Match(const Packet &actual)
	{
		// Normal local prediction echoes the latest input. Skip scanning
		// older packets unless we are resolving an outstanding delay.
		if(!lag && !silent && Equal(actual,Behind(0)))
		{
			evidence=0;
			return;
		}
		int first=-1,matches=0;
		for(int d=0;d<count;++d)
			if(Equal(actual,Behind(d))){if(first<0)first=d;++matches;}
		if(first<0)
		{
			if(count<Capacity && silent==count-1 && !actual.m_Direction && !actual.m_Jump && !actual.m_Hook && !(actual.m_Fire&1))
				++silent;
			else silent=0;
			lag=evidence=0;
			return;
		}
		// At startup we can date the first command edge even when a
		// steady run makes the subsequent packets indistinguishable.
		if(silent && silent==count-1 && Equal(actual,Behind(silent)))
		{
			lag=silent;
			evidence=2;
			silent=0;
			return;
		}
		silent=0;
		if(matches>1 && lag<count && Equal(actual,Behind(lag)))return;
		if(matches!=1){lag=evidence=0;return;}
		evidence=first==lag?std::min(3,evidence+1):1;
		lag=first;
	}
};
// Only consecutive observed ticks count. Repeated input callbacks are not ticks.
struct FreezeWatch
{
	int last=-1, ticks=0, kind=0;
	bool Observe(int tick,bool inside)
	{
		if(!inside){last=-1;ticks=0;return false;}
		if(last<0 || tick<last || tick-last>1)ticks=1;
		else if(tick==last)return false;
		else if(ticks<181)++ticks;
		last=tick;
		return ticks==180;
	}
};
constexpr int Slots=4;
using Roster=std::array<int,Slots>;
constexpr Roster EmptyRoster{-1,-1,-1,-1};

#define LEGION_SQUAD_INTENTS 1
enum class Role { Attack, Defend, Rescue, Support };
struct Intent
{
	int id=-1,tick=-1,target=-1;
	Role role=Role::Support;
	int dir=0,jump=0,hook=0,x=0,y=0;
	bool Current(int expected,int now) const {return expected>=0 && id==expected && tick==now;}
};
using Orders=std::array<Intent,Slots>;
inline bool Claimed(const Orders &orders,int self,int target,int now)
{
	for(const auto &p:orders)
		if(p.id>=0 && p.id!=self && p.tick==now && p.target==target &&
			(p.role==Role::Attack || p.role==Role::Defend))return true;
	return false;
}
// A short neutral input at the apex should not erase a learned reversal.
// Longer stops break the cadence, as do missing observations.
struct Turn
{
	int heading=0,run=0,turnPeriod=0,pause=0;
	void Observe(int dir,int elapsed)
	{
		if(elapsed>3 || elapsed<1){*this={};elapsed=1;}
		if(!dir)
		{
			pause+=elapsed;
			if(pause>2)*this={};
			return;
		}
		if(dir!=heading)
		{
			turnPeriod=dir*heading<0?run+pause:0;
			heading=dir;
			run=0;
		}
		else run+=pause;
		pause=0;
		run=std::min(150,run+elapsed);
		// A single reversal is not a permanent ban on direct pursuits.
		// Allow timing jitter, then discard a missed reversal.
		if(turnPeriod && (run>=150 || run>turnPeriod+std::max(3,turnPeriod/2)))turnPeriod=0;
	}
};

// Only divert a rescuer facing imminent danger for an actual freeze.
// Keep geometry penalties soft: a wall can have a navigable detour.
inline bool CanAssist(bool frozen,bool danger){return frozen || !danger;}

// Keep existing assignments for near ties, but allow a safe teammate
// to take over from a rescuer headed into a hazard.
inline float RescueCost(float gap,float future,bool blocked,bool crowded,bool danger,bool retained,bool attached)
{
	const float drift=std::clamp(future-gap,-48.f,48.f);
	return gap+drift*0.5f+(blocked?2048.f:crowded?128.f:0.f)+
		(danger?512.f:0.f)+(retained?0.f:32.f)+(attached?0.f:80.f);
}
// A mask represents up to four occupied rescuers. Iterate in descending
// order so an ally can't be allocated twice in a single pass.
class RescueMatcher
{
	struct Choice
	{
		int frozen=0,owner=0,count=0;
		float cost=0;
		Roster jobs=EmptyRoster;
		bool Better(const Choice &other)const
		{
			if(frozen!=other.frozen)return frozen>other.frozen;
			if(owner!=other.owner)return owner>other.owner;
			if(count!=other.count)return count>other.count;
			return cost<other.cost;
		}
	};
	std::array<Choice,1<<Slots> m_Best{};
public:
	void Add(int id,bool frozen,bool owner,const std::array<float,Slots> &cost)
	{
		for(int mask=(1<<Slots)-2;mask>=0;--mask)
		{
			if(mask && !m_Best[mask].count)continue;
			for(int s=0;s<Slots;++s)
			{
				if((mask&(1<<s)) || cost[s]<0.f)continue;
				auto next=m_Best[mask];
				next.jobs[s]=id;
				next.cost+=cost[s];
				next.frozen+=frozen;
				next.owner+=owner;
				++next.count;
				auto &best=m_Best[mask|(1<<s)];
				if(next.Better(best))best=next;
			}
		}
	}
	Roster Result()const
	{
		Choice best;
		for(const auto &candidate:m_Best)if(candidate.Better(best))best=candidate;
		return best.jobs;
	}
};
inline int MainMode(int value){return value==1?Aggressive:value==2?Hybrid:Off;}
inline int ConnectionSlot(int selected,bool background){return selected ^ int(background);}
// Extra-slot cameras leave the native connection selector unchanged.
inline int SelectedSlot(int native,int view){return view>=2 && view<Slots?view:native;}
inline int StatusSlot(int selected,const std::array<int,Slots> &modes)
{
	if(selected>=0 && selected<Slots && modes[selected])return selected;
	for(int i=0;i<Slots;++i)if(modes[i])return i;
	return -1;
}
inline bool ManualSelected(int view,int initialized,int mode,bool owned,bool release)
{
	return view>=2 && view<Slots && view==initialized && mode==Off && !owned && !release;
}
inline int Share(float frame,int active)
{
	return (frame>0.019f?2300:frame>0.f && frame<0.011f?2600:3400)/std::clamp(active,1,Slots);
}
inline bool AllowedName(const char *list,const char *name)
{
	if(!name || !*name || !list)return false;
	const size_t n=std::strlen(name);
	while(*list)
	{
		while(*list==' ' || *list==',')++list;
		const char *end=list;
		while(*end && *end!=',')++end;
		const char *trim=end;
		while(trim>list && trim[-1]==' ')--trim;
		if((size_t)(trim-list)==n && std::strncmp(list,name,n)==0)return true;
		list=end;
	}
	return false;
}
inline bool Eligible(int mode,int id,int owner,int self,bool allowed,bool frozen,bool needsReturn=false)
{
	if(id==self || mode==Off)return false;
	return mode==Guardian ? (id==owner || allowed)&&frozen : id!=owner&&!allowed&&(!frozen||needsReturn);
}
inline bool RescueEnabled(int mode,bool enabled)
{
	return mode==Guardian || mode==Hybrid || (mode==Aggressive && enabled);
}
inline bool ProtectedHook(int hooked,int target,bool rescue,bool allied)
{
	return hooked>=0 && allied && !(rescue && hooked==target);
}
inline int FollowDirection(float delta,float vx,float desired)
{
	const float error=std::abs(delta)-desired;
	if(error<24.f && error>-24.f)
		return std::abs(vx)>1.5f?(vx>0?-1:1):0;
	const int toward=delta>=0?1:-1;
	return error>0?toward:-toward;
}
// Compare only equally long, completed rollouts. A dangerous reaction
// dominates the average rather than being hidden by an optimistic branch.
inline float RobustScore(float nominal,float alternate,float counter)
{
	const float worst=std::min(nominal,std::min(alternate,counter));
	return 0.7f*worst+0.3f*(nominal+alternate+counter)/3.f;
}
// Lower rank is better. Favor reachable targets and keep a modest lock
// bonus rather than bouncing between equally good nearby players.
inline float TargetRank(float distance,float closing,float freezeDistance,bool blocked,bool locked)
{
	return 0.65f*distance+0.35f*closing+0.45f*freezeDistance+
		(blocked?220.f:0.f)-(locked && !blocked?135.f:0.f);
}
inline float Progress(float oldGap,float gap,float oldHazard,float hazard)
{
	const float approach=2.f*(oldGap-gap);
	// A capped distance means the local tile scan lost the strip. Don't
	// attribute the scan boundary to an action or infer a new direction.
	if(oldHazard>=192.f || hazard>=192.f)return approach;
	const float push=oldHazard-hazard;
	return std::abs(push)<0.5f ? approach : 3.f*push+std::clamp(approach,-std::abs(push),std::abs(push));
}
inline float Learn(float previous,float observed)
{
	return std::clamp(previous*0.9f+std::clamp(observed,-120.f,120.f)*0.1f,-60.f,60.f);
}
inline int CombatHorizon(int requested,int power,bool busy,bool adaptive)
{
	const int limit=power==0?18:power==1?50:100;
	return std::clamp(requested,6,adaptive&&busy?std::min(limit,16):limit);
}
// Fixed-size flood search is a geometric hint, not a physics path.
// Return a cell up to two steps along the best reachable route.
template<int N,class Passable> int FindWaypoint(Passable passable,int start,int gx,int gy)
{
	static_assert(N>2 && N%2==1);
	if(start<0||start>=N*N)return start;
	std::array<int,N*N> parent{},queue{};
	parent.fill(-1);
	parent[start]=start;
	int head=0,tail=0,best=start,bestDist=1000000;
	queue[tail++]=start;
	while(head<tail)
	{
		const int i=queue[head++],x=i%N,y=i/N;
		const int d=(x-gx)*(x-gx)+(y-gy)*(y-gy);
		if(d<bestDist){bestDist=d;best=i;}
		if(!d)break;
		for(int j=0;j<4;++j)
		{
			const int nx=x+(j==0?1:j==1?-1:0),ny=y+(j==2?1:j==3?-1:0);
			if(nx<0||ny<0||nx>=N||ny>=N)continue;
			const int next=ny*N+nx;
			if(parent[next]!=-1)continue;
			if(!passable(next)){parent[next]=-2;continue;}
			parent[next]=i;queue[tail++]=next;
		}
	}
	while(best!=start && parent[best]!=start && parent[parent[best]]!=start)best=parent[best];
	return best;
}
template<int N> int Waypoint(const std::array<bool,N*N>&freeCells,int start,int gx,int gy)
{
	return FindWaypoint<N>([&](int i){return freeCells[i];},start,gx,gy);
}
// AI commands either release a held button (+1), leave the counter
// alone, or send a complete tap (+2). The counter wraps at the mask.
inline bool Tapped(int before,int after){return !(before&1) && before!=after;}
inline int Fire(int counter,bool press,int mask)
{
	counter &= mask;
	if(press && !(counter&1))return (counter+2)&mask;
	return (counter+(counter&1))&mask;
}
}
