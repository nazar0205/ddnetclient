#include "dummy_logic.h"
#include <cassert>
#include <iostream>
int main()
{
	using namespace dummy_ai;
	for(int view=-1;view<=Slots;++view)for(int initialized=-1;initialized<=Slots;++initialized)
		for(int mode=Off;mode<=Hybrid;++mode)for(bool owned:{false,true})for(bool release:{false,true})
			assert(ManualSelected(view,initialized,mode,owned,release)==(view>=2&&view<Slots&&view==initialized&&mode==Off&&!owned&&!release));
	for(int n=2;n<=Slots;++n)
	{
		std::array<std::array<float,6>,Slots> cost;
		for(auto &row:cost)row.fill(1e30f);
		for(int i=0;i<n;++i){cost[i][0]=float(i);cost[i][i+1]=10.f;}
		auto assignment=Assign(cost);
		assert(assignment[0]==0);
		for(int i=1;i<n;++i)assert(assignment[i]==i+1);
		assert(n*Share(.025f,n)<=2300);
		cost[0].fill(1e30f);
		assert(Assign(cost)[1]==0);
	}
	for(int type:{Normal,Deep,Live})
	{
		FreezeWindow ok({type,type|Normal}),lost({type,type}),outside({type,0});
		for(int i=0;i<180;++i)
		{
			assert(!ok.Stable());
			ok.Tick({type,type});
			lost.Tick({i==45?0:type,i==44?0:type});
			outside.Tick({type,0});
		}
		assert(ok.Stable() && !lost.Stable() && !outside.Stable());
		assert(lost.thawed && lost.exited && lost.temporary && outside.temporary);
	}
	assert(!(FreezeSample{Normal,Live}.Inside()));
	assert(IntermediateFreezeReward(false)==450.f && IntermediateFreezeReward(true)==0.f);
	FreezeWindow temporaryResult({Normal,0});
	for(int i=0;i<180;++i)temporaryResult.Tick({Normal,0});
	assert(!temporaryResult.Stable() && temporaryResult.temporary);
	std::cout<<"PASS intermediate planning reward does not change sustained-freeze outcome\n";
	assert(AllowedName("Alice, Bob,Player One","Bob"));
	assert(AllowedName("Alice, Bob,Player One","Player One"));
	assert(!AllowedName("Alice, Bob","Bo"));
	assert(!AllowedName("","Alice"));
	assert(!Eligible(Guardian,2,0,1,false,true));
	assert(Eligible(Guardian,2,0,1,true,true));
	assert(Eligible(Guardian,0,0,1,false,true));
	assert(!Eligible(Guardian,0,0,1,false,false));
	assert(!Eligible(Aggressive,0,0,1,true,false));
	assert(Eligible(Aggressive,2,0,1,false,false));
	assert(!Eligible(Aggressive,2,0,1,true,false));
	assert(!Eligible(Hybrid,2,0,1,true,false));
	assert(RescueEnabled(Hybrid,false) && RescueEnabled(Guardian,false));
	assert(RescueEnabled(Aggressive,true) && !RescueEnabled(Aggressive,false));
	assert(ProtectedHook(2,3,false,true));
	assert(!ProtectedHook(2,2,true,true));
	assert(!Eligible(Aggressive,2,0,1,false,true));
	assert(Eligible(Aggressive,2,0,1,false,true,true));
	assert(!Eligible(Aggressive,2,0,1,true,true,true));
	assert(!Eligible(Aggressive,0,0,1,false,true,true));
	assert(CombatHorizon(100,2,false,true)==100);
	assert(FollowDirection(500,0,300)==1);
	assert(FollowDirection(100,0,300)==-1);
	assert(FollowDirection(300,0,300)==0);
	assert(FollowDirection(-500,0,300)==-1);
	for(int i=0;i<64;++i)
	{
		assert(!(Fire(i,true,63)&1));
		assert(!(Fire(i,false,63)&1));
		assert(Fire(i,false,63)==((i+(i&1))&63));
	}
	assert(RobustScore(100.f,100.f,100.f)>99.f);
	assert(RobustScore(1000.f,-10000.f,1000.f)<-5000.f);
	assert(Learn(0.f,100.f)>0.f && Learn(0.f,-100.f)<0.f);
	assert(TargetRank(200,150,30,false,true)<TargetRank(200,150,30,false,false));
	assert(TargetRank(200,150,30,true,false)>TargetRank(200,150,30,false,false));
	assert(CombatHorizon(50,2,false,true)==50);
	assert(CombatHorizon(50,2,true,true)==16);
	assert(CombatHorizon(50,0,false,true)==18);
	std::array<bool,25> cells{};cells.fill(true);
	cells[2*5+3]=false;cells[1*5+3]=false;
	const int waypoint=Waypoint<5>(cells,12,4,2);
	assert(waypoint!=12 && cells[waypoint]);
	cells.fill(false);assert(Waypoint<5>(cells,12,4,2)==12);
	std::cout<<"PASS combat robust scoring, session adaptation, adaptive horizon and bounded navigation\n";
	std::cout<<"PASS dummy whitelist, modes, distance control and fire counter\n";
}
