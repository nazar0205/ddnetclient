#include "ai_budget.h"
#include "dummy_logic.h"
#include <cassert>
#include <iostream>
int main()
{
	using namespace dummy_ai;
	struct Packet
	{
		int m_Direction=0,m_Jump=0,m_Hook=0,m_TargetX=0,m_TargetY=0,m_Fire=0;
	};
	auto packet=[](int t){return Packet{t%3-1,t%5==1,t%7==0,100+t,1-t,t%64};};
	for(int lag:{0,1,2,3,5,8,11})
	{
		InputHistory<Packet> h;
		for(int t=0;t<42;++t)
		{
			if(t)
			{
				const auto actual=t<=lag?Packet{}:packet(t-lag-1);
				h.Observe(t,actual);
				h.Observe(t,actual);
				assert(h.Delay()==(t>lag?lag:0));
				for(int j=0;j<h.Delay();++j)
					assert(h.Equal(h.Behind(j),packet(t-j-1)));
			}
			h.Record(t,Packet{});
			h.Record(t,packet(t));
			for(int j=0;j<h.Delay();++j)
				assert(h.Equal(h.Pending(t,j),packet(t-j-1)));
			assert(h.count==std::min(t+1,h.Capacity));
		}
		h.Observe(42,Packet{});
		assert(!h.Delay());
		h.Record(45,packet(45));
		assert(h.count==1 && !h.Delay());
		h.Observe(41,packet(40));
		assert(!h.count && !h.Delay());
	}
	InputHistory<Packet> held;
	for(int t=10;t<40;++t)
	{
		if(t>10)held.Observe(t,packet(1));
		held.Record(t,packet(1));
		assert(!held.Delay());
	}
	held.Record(40,packet(2));
	held.Observe(41,packet(1));
	assert(!held.Delay());
	InputHistory<Packet> interrupted;
	interrupted.Record(0,packet(4));
	interrupted.Observe(1,Packet{});
	assert(interrupted.PursuitDelay()==1 && !interrupted.Delay());
	interrupted.Record(1,packet(5));
	assert(interrupted.PursuitDelay()==1 && interrupted.Equal(interrupted.Pending(1,0),packet(4)));
	interrupted.Observe(2,packet(8));
	assert(!interrupted.PursuitDelay() && !interrupted.Delay());
	for(int i=0;i<64;++i)
	{
		assert(Tapped(i,Fire(i,true,63))==!(i&1));
		assert(!Tapped(i,Fire(i,false,63)));
	}
	InputHistory<Packet> jitter;
	for(int t=0;t<=45;++t)
	{
		if(t)jitter.Observe(t,t<=3?Packet{}:packet(t-(t<10?4:6)));
		if(t==9)assert(jitter.Delay()==3 && !jitter.Settling(t));
		if(t==10)assert(!jitter.Delay() && jitter.Settling(t));
		if(t==11)assert(jitter.Delay()==5 && jitter.Settling(t));
		if(t==43)assert(jitter.Delay()==5 && !jitter.Settling(t));
		jitter.Record(t,packet(t));
	}
	jitter.Record(51,packet(0));
	assert(!jitter.Delay() && !jitter.Settling(51));
	static_assert(Slots==4);
	assert(StatusSlot(0,{0,0,0,0})==-1);
	assert(StatusSlot(2,{1,0,2,1})==2);
	assert(StatusSlot(1,{0,0,0,3})==3);
	assert(StatusSlot(-1,{0,2,0,0})==1);
	CAiBudget ledger;
	assert(ledger.Slice(1,.016f,4,0,false)==850);
	assert(ledger.Slice(1,.016f,4,0,false)==850);
	assert(ledger.Slice(1,.016f,4,1,false)==3400/3);
	assert(ledger.Slice(2,.025f,4,1,true)==460);
	Turn turn;
	for(int i=0;i<8;++i)turn.Observe(-1,1);
	turn.Observe(0,1);turn.Observe(1,1);
	assert(turn.turnPeriod==9 && turn.run==1);
	for(int i=0;i<3;++i)turn.Observe(0,1);
	assert(!turn.heading && !turn.turnPeriod);
	turn.Observe(1,1);turn.Observe(-1,12);
	assert(!turn.turnPeriod && turn.run==1);
	turn.Observe(1,1);
	for(int i=0;i<12;++i)turn.Observe(1,1);
	assert(!turn.turnPeriod && turn.run==13);
	turn.Observe(0,3);
	assert(!turn.heading && !turn.run);
	for(int i=0;i<6;++i)turn.Observe((i/3)%2?-1:1,2);
	assert(turn.turnPeriod==6 && turn.run==6);
	turn.Observe(1,1);
	assert(turn.turnPeriod==6 && turn.heading==1);
	Orders orders{};
	for(int i=0;i<Slots;++i)
	{
		orders[i]={i,10,7+i,Role::Attack};
		assert(orders[i].Current(i,10) && !orders[i].Current(i+1,10));
		assert(!Claimed(orders,i,7+i,10) && Claimed(orders,(i+1)%Slots,7+i,10));
		assert(!Claimed(orders,(i+1)%Slots,7+i,11));
	}
	orders[0].role=Role::Rescue;
	assert(!Claimed(orders,1,7,10));
	orders[0].role=Role::Defend;
	assert(Claimed(orders,1,7,10));
	for(bool frozen:{false,true})
	{
		RescueMatcher pair;
		const float cost=CanAssist(frozen,true)?RescueCost(100,100,true,false,true,false,false):-1.f;
		pair.Add(7,frozen,false,{-1.f,cost,-1.f,-1.f});
		pair.Add(8,frozen,false,{cost,-1.f,-1.f,-1.f});
		assert((pair.Result()==(frozen?Roster{8,7,-1,-1}:EmptyRoster)));
	}
	assert(CanAssist(false,false) && CanAssist(true,false));
	RescueMatcher relief;
	const float danger=RescueCost(64,48,false,false,true,true,true);
	const float clear=RescueCost(160,144,false,false,false,false,false);
	const float wall=RescueCost(32,32,true,false,false,false,false);
	relief.Add(7,true,true,{danger,clear,wall,-1.f});
	assert((relief.Result()==Roster{-1,7,-1,-1}));
	assert(RescueCost(160,180,false,false,false,false,false)>clear);
	assert(RescueCost(160,180,false,false,false,true,false)<clear);
	assert(RescueCost(160,144,false,true,false,false,false)>clear);
	RescueMatcher match;
	match.Add(7,true,true,{1.f,2.f,-1.f,-1.f});
	match.Add(8,true,false,{3.f,-1.f,-1.f,-1.f});
	assert((match.Result()==Roster{8,7,-1,-1}));
	match.Add(9,false,false,{0.f,0.f,100.f,50.f});
	assert((match.Result()==Roster{8,7,-1,9}));
	match.Add(10,true,false,{0.f,-1.f,-1.f,1000.f});
	assert((match.Result()==Roster{8,7,9,10}));
	FreezeWatch watch;
	for(int tick=0;tick<179;++tick)
	{
		assert(!watch.Observe(tick,true));
		assert(!watch.Observe(tick,true));
	}
	assert(!watch.Observe(179,false));
	for(int tick=180;tick<359;++tick)assert(!watch.Observe(tick,true));
	assert(watch.Observe(359,true));
	assert(!watch.Observe(359,true) && !watch.Observe(360,true));
	assert(!watch.Observe(362,true) && watch.ticks==1);
	assert(!watch.Observe(1,true) && watch.ticks==1);
	assert(TargetRank(150,150,30,false,true)<TargetRank(60,60,30,false,false));
	assert(TargetRank(150,150,30,true,true)>TargetRank(60,60,30,false,false));
	assert(MainMode(0)==Off && MainMode(1)==Aggressive && MainMode(2)==Hybrid && MainMode(3)==Off);
	assert(ConnectionSlot(0,false)==0 && ConnectionSlot(0,true)==1);
	assert(ConnectionSlot(1,false)==1 && ConnectionSlot(1,true)==0);
	assert(SelectedSlot(0,0)==0 && SelectedSlot(1,0)==1);
	assert(SelectedSlot(0,2)==2 && SelectedSlot(1,3)==3);
	assert(ManualSelected(2,2,Off,false,false) && ManualSelected(3,3,Off,false,false));
	assert(!ManualSelected(4,4,Off,false,false) && !ManualSelected(2,3,Off,false,false));
	assert(!ManualSelected(2,2,Aggressive,false,false) && !ManualSelected(2,2,Off,true,false) && !ManualSelected(2,2,Off,false,true));
	assert(Share(0.016f,1)==3400 && Share(0.016f,4)==850 && Share(0.025f,4)==575);
	assert(Share(0.016f,5)==850);
	std::cout<<"PASS Legion four slots, input ownership and nominal CPU shares\n";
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
	assert(Progress(80,100,100,90)>0);
	assert(Progress(80,60,90,100)<0);
	assert(Progress(90,80,192,192)>0);
	assert(Progress(90,80,191,192)==20);
	assert(Learn(0.f,100.f)>0.f && Learn(0.f,-100.f)<0.f);
	assert(TargetRank(200,150,30,false,true)<TargetRank(200,150,30,false,false));
	assert(TargetRank(200,150,30,true,false)>TargetRank(200,150,30,false,false));
	assert(CombatHorizon(50,2,false,true)==50);
	assert(CombatHorizon(50,2,true,true)==16);
	assert(CombatHorizon(50,0,false,true)==18);
	std::array<bool,25> cells{};cells.fill(true);
	cells[2*5+3]=false;cells[1*5+3]=false;
	int probes=0;
	assert(FindWaypoint<5>([&](int){++probes;return true;},12,2,2)==12 && probes==0);
	std::array<int,25> calls{};
	assert(FindWaypoint<5>([&](int i){assert(!calls[i]++);return cells[i];},12,4,2)==Waypoint<5>(cells,12,4,2));
	const int waypoint=Waypoint<5>(cells,12,4,2);
	assert(waypoint!=12 && cells[waypoint]);
	cells.fill(false);assert(Waypoint<5>(cells,12,4,2)==12);
	std::cout<<"PASS combat robust scoring, session adaptation, adaptive horizon and bounded navigation\n";
	std::cout<<"PASS dummy whitelist, modes, distance control and fire counter\n";
}
