#pragma once
#include <algorithm>
#include <cstring>
#include <cmath>
#include <array>

namespace dummy_ai
{
enum FreezeMask { Normal=1, Deep=2, Live=4 };
struct FreezeSample
{
	int state,zone;
	bool Inside() const { return (state&zone)!=0; }
};
struct FreezeWindow
{
	static constexpr int Duration=180;
	FreezeSample previous;
	int ticks=0;
	bool temporary=false,thawed=false,exited=false,continuous;
	explicit FreezeWindow(FreezeSample start):previous(start),temporary(start.state && !start.zone),continuous(start.Inside()) {}
	void Tick(FreezeSample now)
	{
		temporary|=now.state && !now.zone;
		thawed|=previous.state && !now.state;
		exited|=previous.zone && !now.zone;
		continuous&=now.Inside();
		previous=now;
		++ticks;
	}
	bool Stable() const { return continuous && ticks>=Duration; }
};
// Planning feedback is distinct from the 180-tick completion criterion.
// A new intermediate freeze receives a one-time shaping reward; merely
// refreshing an existing freeze does not. FreezeWindow is unchanged.
inline float IntermediateFreezeReward(bool initiallyFrozen){return initiallyFrozen?0.f:450.f;}
enum Mode { Off=0, Aggressive=1, Guardian=2, Hybrid=3 };
// Main config has no Guardian position: 0 Off, 1 Aggressive, 2 Hybrid.
inline int MainMode(int value){return value==1?Aggressive:value==2?Hybrid:Off;}
inline int ConnectionSlot(int selected,bool background){return selected ^ int(background);}
constexpr int Slots=5;
inline bool ManualSelected(int view,int initialized,int mode,bool owned,bool release)
{
	return view>=2 && view<Slots && view==initialized && mode==Off && !owned && !release;
}
inline int Share(float frame,int active)
{
	return (frame>0.019f?2300:frame>0.f && frame<0.011f?2600:3400)/std::clamp(active,1,Slots);
}
inline int DualLimit(float frame){return Share(frame,2);}
template<size_t N>
std::array<int,Slots> Assign(const std::array<std::array<float,N>,Slots> &cost)
{
	std::array<int,Slots> result;
	result.fill(-1);
	std::array<bool,N> taken{};
	for(int pass=0;pass<Slots;++pass)
	{
		float best=1e20f;
		int slot=-1,id=-1;
		for(int s=0;s<Slots;++s)
			if(result[s]<0)
				for(size_t i=0;i<N;++i)
					if(!taken[i] && cost[s][i]<best)
					{
						slot=s;id=int(i);best=cost[s][i];
					}
		if(slot<0)break;
		taken[id]=true;
		result[slot]=id;
	}
	return result;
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
		(blocked?220.f:0.f)-(locked?48.f:0.f);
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
template<int N> int Waypoint(const std::array<bool,N*N>&freeCells,int start,int gx,int gy)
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
		for(int j=0;j<4;++j)
		{
			const int nx=x+(j==0?1:j==1?-1:0),ny=y+(j==2?1:j==3?-1:0);
			if(nx<0||ny<0||nx>=N||ny>=N)continue;
			const int next=ny*N+nx;
			if(parent[next]>=0||!freeCells[next])continue;
			parent[next]=i;queue[tail++]=next;
		}
	}
	while(best!=start && parent[best]!=start && parent[parent[best]]!=start)best=parent[best];
	return best;
}
inline int Fire(int counter,bool press,int mask)
{
	counter &= mask;
	if(press && !(counter&1))return (counter+2)&mask;
	return (counter+(counter&1))&mask;
}
}
