#include <game/client/avoid/avoid.h>
#include <game/client/avoid/hammer.h>
#include <game/client/avoid/hook_aim.h>
#include <game/client/avoid/dummy_ai.h>
#include <game/client/avoid/air_hold.h>
#include <game/client/avoid/dummy_ai_49.h>
#include <game/client/avoid/dummy_ai_51.h>
#include <game/client/avoid/dummy_ai_66.h>
#include <game/client/avoid/air_hold_49.h>
#include <game/mapbugs.h>
#include "legacy.h"
#include <cstdlib>
#include <cstring>
#include <vector>
#include <type_traits>

static void Require(bool ok, const char *what)
{
	if(!ok) { std::fprintf(stderr, "FAILED %s\n", what); std::exit(1); }
}
class AvoidFixture
{
public:
	void VerifyDefense()
	{
#include "defaults.h"
		g_Config.m_ClAvoid=1;
		g_Config.m_ClAvoidAntiDeath=0;
		g_Config.m_ClAvoidAntiLiveFreeze=1;
		Require(CAvoid::Protected(CAvoid::Death|CAvoid::Live)==CAvoid::Live,"mixed hazard filtering");
		g_Config.m_ClAvoidAntiHammer=0;
		g_Config.m_ClAvoidAntiPull=1;
		Require(CAvoid::Enabled(CAvoid::Freeze|CAvoid::Hammer|CAvoid::Pull),"independent pull and hammer");
		CAvoid bot;
		CAiBudget shared;
		shared.Begin(w.GameTick(),0.016f,true);
		Require(shared.Available(CAiBudget::Dummy)<shared.Remaining()/2,"reserve before Avoid");
		shared.PrioritizeAvoid();
		Require(!shared.Available(CAiBudget::Hold) && shared.Available(CAiBudget::Dummy)<=400,"immediate priority");
		auto *p=w.GetCharacterById(0);
		p->m_FreezeTime=2;
		auto input=manual;
		Require(!bot.Override(w,0,input),"no control while frozen");
		p->m_FreezeTime=0;
		++w.m_GameTick;
		Require(!bot.Override(w,0,input) && bot.m_RecoveryEnd>w.GameTick(),"safe recovery preserves input");
		Require(shared.Available(CAiBudget::Avoid)>0,"avoid available");
		++w.m_GameTick;
		auto core=p->GetCore();
		core.m_Pos.x+=8.f;
		p->SetCore(core);
		g_Config.m_ClAvoidPingCompensation=1;
		bot.Override(w,0,input,8);
		Require(std::strstr(bot.Status(),"correction")!=nullptr,"position correction");
		CAvoid::Context ctx{0};
		ctx.limit=8;
		ctx.deadline=CAvoid::Clock::now()+std::chrono::seconds(1);
		ctx.delay=1;
		ctx.previous={-1,0,0,10,0};
		CAvoid::Plan plan{{1,0,0,10,0}};
		bot.m_Entries=bot.m_CacheHits=0;
		auto first=bot.Simulate(w,input,plan,8,CAvoid::Scenario::Hold,ctx,5);
		const auto position=bot.m_Work.points[1];
		auto cached=bot.Simulate(w,input,plan,8,CAvoid::Scenario::Hold,ctx,5);
		Require(first.complete && cached.complete && first.safe==cached.safe && bot.m_CacheHits==1 && ctx.runs==1,"cache hit");
		auto delayed=bot.Simulate(w,input,plan,8,CAvoid::Scenario::Delayed,ctx,5);
		Require(delayed.complete && ctx.runs==2 && position!=bot.m_Work.points[1],"independent delayed branch");
		Require(ctx.tails>0,"extended safety check");
		std::puts("PASS mixed hazards, CPU priority, thaw, corrections, delayed input, tail and cache");
#include "defaults.h"
	}
	void VerifyInput()
	{
		CDummyAI bot;
		auto *self=Spawn(1,480,561,0,0);
		auto *target=Spawn(2,580,561,8,0);
		Column(20,TILE_FREEZE);
		CDummyAI::Action action{1,0,1,true,vec2(100,0)};
		auto actual=bot.Input(w,*self,target,action,0,false,0);
		bot.m_Sim.CopyWorldAvoid(&w);
		auto trial=bot.Input(bot.m_Sim,*bot.m_Sim.GetCharacterById(1),bot.m_Sim.GetCharacterById(2),action,0,false,0);
		Require(!actual.m_Hook && !trial.m_Hook && actual.m_Direction==trial.m_Direction &&
			actual.m_Fire==trial.m_Fire && actual.m_TargetX==trial.m_TargetX && actual.m_TargetY==trial.m_TargetY,
			"first-tick hook release parity");
		std::puts("PASS first-tick hook release parity");
		CDummyAI::Profile profile{};
		profile.hook=0.9f;
		const auto model=profile.Predict(500,true,true,true);
		float sum=0.f;
		for(int j=0;j<model.count;++j)sum+=model.paths[j].probability;
		Require(model.count==4 && std::abs(sum-1.f)<0.0001f && model.paths[1].reaction==CDummyAI::Anchor,"hook probability");
		profile.hook=0.f;
		profile.lastJump=499;
		Require(profile.Predict(500,true,true,true).paths[1].reaction==CDummyAI::DoubleJump,"jump probability");
		Require(model.Robust({80,80,80,80})>model.Robust({120,120,120,-100}),"robust multi-path ranking");
		std::puts("PASS normalized forecasts, jump and hook adaptation, downside risk");
	}
	static constexpr int W = 32, H = 22;
	CTile tiles[W*H]{}, front[W*H]{};
	CSpeedupTile speed[W*H]{};
	CTeleTile tele[W*H]{};
	CCollision map;
	CTuningParams tuning[256]{};
	CMapBugs bugs;
	CGameWorld w;
	CNetObj_PlayerInput manual{};
	int duration = 32;
	int lead = 0;
	bool loss = false, hammer = false;
	void Row(int y, int type)
	{
		for(int x = 1; x < W-1; ++x) tiles[y*W+x].m_Index = type;
	}
	void Column(int x, int type)
	{
		for(int y = 1; y < H-1; ++y) tiles[y*W+x].m_Index = type;
	}
	CCharacter *Spawn(int id, int x, int y, int vx, int vy, bool pull = false)
	{
		CNetObj_Character snap{};
		snap.m_X = x; snap.m_Y = y;
		snap.m_VelX = vx * 256; snap.m_VelY = vy * 256;
		snap.m_HookedPlayer = pull ? 0 : -1;
		snap.m_HookState = pull ? HOOK_GRABBED : HOOK_IDLE;
		snap.m_HookX = 336; snap.m_HookY = y;
		snap.m_Weapon = hammer ? WEAPON_HAMMER : WEAPON_GUN;
		snap.m_AmmoCount = 10;
		auto *p = new CCharacter(&w, id, &snap);
		p->m_IsLocal = id == 0;
		p->m_GameTeam = 0;
		w.InsertEntity(p);
		return p;
	}
	explicit AvoidFixture(int which)
	{
		map.m_Width = W; map.m_Height = H;
		map.m_pTiles = tiles; map.m_pFront = front;
		map.m_pSpeedup = speed; map.m_pTele = tele;
		map.m_HasHookTeleIns = false;
		w.Init(&map, tuning, &bugs);
		w.m_LocalClientId = 0;
		w.m_GameTick = 500;
		w.m_WorldConfig = {};
		auto &cfg = w.m_WorldConfig;
		cfg.m_IsDDRace = cfg.m_PredictTiles = cfg.m_PredictDDRace = cfg.m_PredictWeapons = true;
		cfg.m_PredictFreeze = 1;
		cfg.m_InfiniteAmmo = true;
		w.m_Core.InitSwitchers(0);
		manual.m_TargetX = 200;
		manual.m_PlayerFlags = PLAYERFLAG_PLAYING;
		Row(0, TILE_SOLID); Row(18, TILE_SOLID);
		Column(0, TILE_SOLID); Column(W-1, TILE_SOLID);
		int vx = 0, vy = 0, y = 561;
		auto fall = [&] { y = 336; vy = 9; Row(14, TILE_FREEZE); };
		auto rush = [&] { vx = 14; manual.m_Direction = 1; Column(15, TILE_FREEZE); };
		switch(which)
		{
		case 0: fall(); break;
		case 1: rush(); break;
		case 2: rush(); Row(16, TILE_SOLID); break;
		case 3: y = 336; Row(9, TILE_FREEZE); Row(11, TILE_FREEZE); Column(9, TILE_FREEZE); Column(11, TILE_FREEZE); break;
		case 4:
			// A 210-unit wall exceeds the height of one ground jump. No steering
			// or hook alternative for the current planner on this trace.
			vx = 10; manual.m_Direction = 1; duration = 50;
			for(int row = 11; row <= 17; ++row) tiles[row*W+21].m_Index = TILE_FREEZE;
			g_Config.m_ClAvoidAutoHook = g_Config.m_ClAvoidAutoMove = g_Config.m_ClAvoidAutoBrake = 0;
			g_Config.m_ClAvoidAutoPrediction = 0;
			g_Config.m_ClAvoidPrediction = 46;
			g_Config.m_ClAvoidReactionThreshold = 44;
			break;
		case 5: fall(); Row(7, TILE_SOLID); g_Config.m_ClAvoidAutoJump = 0; break;
		case 6: case 7: Column(11, TILE_FREEZE); break;
		case 8: hammer = true; Row(15, TILE_FREEZE); break;
		case 9: Column(11, TILE_FREEZE); manual.m_Direction = 1; break;
		case 10: rush(); Column(15, TILE_DEATH); break;
		case 11: rush(); vx = 0; speed[17*W+11].m_Force = 255; speed[17*W+11].m_Type = TILE_SPEED_BOOST_OLD; speed[17*W+11].m_MaxSpeed = 100; break;
		case 12: rush(); tele[17*W+12].m_Type = TILE_TELEIN; tele[17*W+12].m_Number = 1; map.m_TeleOuts[0].push_back(vec2(700, 561)); break;
		case 13: fall(); tuning[0].m_Gravity = 0.9f; tuning[0].m_AirControlAccel = 0.55f; break;
		case 14: rush(); lead = 10; break;
		case 15: rush(); loss = true; break;
		case 16: duration = 10000; break;
		case 17: manual.m_Direction = 1; break;
		case 18: rush(); Column(15, TILE_DFREEZE); break;
		case 19: rush(); Column(15, TILE_LFREEZE); break;
		case 20: Row(16, TILE_FREEZE); manual.m_Direction = 1; break;
		case 21: Row(13, TILE_FREEZE); Row(9, TILE_SOLID); manual.m_Hook = 1; manual.m_TargetX = 0; manual.m_TargetY = -300; break;
		case 22: Column(11, TILE_FREEZE); Row(16, TILE_FREEZE); break;
		case 24: y = 561; Row(13, TILE_FREEZE); Row(9, TILE_SOLID);
			manual.m_Hook = 1; manual.m_TargetX = 0; manual.m_TargetY = -300; break;
		case 25: case 26: Column(11, TILE_FREEZE); duration=150; break;
		case 27: case 28: case 29: hammer=true; Row(15, TILE_FREEZE); break;
		case 30: Column(9, TILE_FREEZE); manual.m_Direction=-1; duration=80; break;
		case 31: Row(16, TILE_FREEZE); manual.m_Direction=1; duration=60; break;
		case 32: case 33: case 34:
			Column(11, TILE_FREEZE); manual.m_Direction = 1; duration = 80;
			g_Config.m_ClAvoidEdgeDistance = which == 32 ? 8 : which == 33 ? 12 : 1;
			break;
		case 35: Column(11, TILE_FREEZE); vx = 7; duration=60; break;
		case 36: Column(9, TILE_FREEZE); vx = -7; duration=60; break;
		case 38: case 39: case 40: case 41: case 42:
			Column(11, TILE_FREEZE); duration=72;
			if(which==40) g_Config.m_ClAvoidAutoReturn=0;
			if(which==42){g_Config.m_ClAvoidMode=2;g_Config.m_ClAvoidSimulationBudget=64;}
			break;
		case 51: case 52: case 53: case 54:
		case 43: case 44: case 45: case 46: case 47:
			hammer=true; Row(15, TILE_FREEZE); break;
		case 48: Column(9, TILE_FREEZE); manual.m_Direction=-1; break;
		case 49: Column(11, TILE_FREEZE); vx=2; break;
		case 55: case 56: case 57:
			fall(); Row(7, TILE_NOHOOK);
			tiles[7*W+(which==55?10:which==56?9:11)].m_Index=TILE_SOLID;
			g_Config.m_ClAvoidAutoJump=0;
			g_Config.m_ClAvoidHookAccuracy=96; g_Config.m_ClAvoidHookCandidates=32;
			g_Config.m_ClAvoidMode=2; g_Config.m_ClAvoidSimulationBudget=64;
			break;
		case 58: case 59:
			y=400; vx=which==58?10:-10;
			Row(6,TILE_SOLID); Column(which==58?13:7,TILE_FREEZE);
			manual.m_Hook=1; manual.m_TargetX=0; manual.m_TargetY=-300; break;
		case 60: y=400; Row(10,TILE_FREEZE); Row(15,TILE_FREEZE); Row(6,TILE_SOLID);
			manual.m_Hook=1; manual.m_TargetX=0; manual.m_TargetY=-300; break;
		case 62: case 63:
			y=400; vx=which==62?12:-12;
			Row(6,TILE_SOLID); Column(which==62?12:8,TILE_FREEZE);
			manual.m_Hook=1; manual.m_TargetX=0; manual.m_TargetY=-300; break;
		case 61: Row(9,TILE_SOLID); manual.m_Hook=1; manual.m_TargetX=0; manual.m_TargetY=-300; break;
		case 50: hammer=true; duration=60; break;
		case 37: Column(11, TILE_FREEZE); duration=96; break;
		case 23: Column(11, TILE_FREEZE); manual.m_Direction = 1; break;
		}
		auto *p = Spawn(0, which == 22 ? 347 : which == 35 ? 347 : which == 36 ? 325 : 336, y, vx, vy);
		Require(!map.TestBox(p->Core()->m_Pos, CCharacterCore::PhysicalSizeVec2()), "spawn inside solid");
		if(which == 24 || (which>=58 && which<=63 && which!=61))
		{
			auto core = p->GetCore();
			core.m_HookState = HOOK_GRABBED;
			core.m_HookPos = vec2(336, which==24 ? 320 : 224);
			p->SetCore(core);
		}
		if(which == 5 || (which>=55 && which<=57))
		{
			auto core = p->GetCore();
			core.m_Jumped = 2; core.m_JumpedTotal = 1;
			p->SetCore(core);
		}
		if(which == 6 || which == 7 || which == 22 || which == 25 || which == 26 || (which >= 37 && which <= 42)) Spawn(1, 600, y, 0, 0, true);
		if(which == 7 || which == 41 || which == 42) Spawn(2, 253, y-35, -1, 0, true);
		if(which>=51 && which<=54) { Spawn(1,376,y,0,0); Spawn(2,304,y-15,0,0); }
		else if(hammer) { Spawn(1, 296, y, 0, 0); Spawn(2, 368, y-15, 0, 0); }
		if(which == 48) { Spawn(1,367,y,-10,0); Spawn(2,402,y,-14,0); }
		if(which == 49) { Spawn(1,304,y,14,0); Spawn(2,404,y,-12,0); }
		if(which == 47) Spawn(3,600,y,0,0,true);
		if(which == 9) { Spawn(1, 305, y, 10, 0); Spawn(2, 270, y, 14, 0); }
		// In the playback world only, enable the same local tile transfer as
		// in trials. The stock predictor lacks player teleports.
		if(which == 12 || hammer) w.m_AvoidTargetId = 0;
	}
	bool Lost()
	{
		auto *p = w.GetCharacterById(0);
		auto k = p->Core();
		return p->m_FreezeTime || k->m_LiveFrozen || k->m_DeepFrozen || k->m_IsInFreeze || p->GameLayerClipped(k->m_Pos);
	}
};
static void CheckControls()
{
#include "defaults.h"
	AvoidFixture f(1);
	CAvoid bot;
	auto manual = f.manual;
	Require(!bot.Override(f.w, 0, manual), "default enabled");
	g_Config.m_ClAvoid = 1;
	g_Config.m_ClAvoidAntiFreeze = 0;
	Require(!bot.Override(f.w, 0, manual), "disabled freeze protection");
	g_Config.m_ClAvoidAntiFreeze = 1;
	g_Config.m_ClAvoidSimulationBudget = 1;
	Require(!bot.Override(f.w, 0, manual), "one-run budget must preserve controls");
	g_Config.m_ClAvoidSimulationBudget = 32;
	g_Config.m_ClAvoidAutoMove = g_Config.m_ClAvoidAutoBrake = 0;
	g_Config.m_ClAvoidAutoJump = 0;
	g_Config.m_ClAvoidAutoHook = g_Config.m_ClAvoidSmartHookRelease = 0;
	Require(!bot.Override(f.w, 0, manual), "disabled actions");
	Require(!std::memcmp(&manual, &f.manual, sizeof(manual)), "manual input changed");
#include "defaults.h"
	g_Config.m_ClAvoid = 1;
	AvoidFixture hook(5);
	auto shoot = hook.manual;
	shoot.m_Fire = 1;
	bot.Override(hook.w, 0, shoot);
	Require(shoot.m_Fire == 1 && shoot.m_TargetX == hook.manual.m_TargetX && shoot.m_TargetY == hook.manual.m_TargetY, "automatic aim during fire");
	shoot.m_Fire = 2;
	bot.Override(hook.w, 0, shoot, 0, 0.016f, true);
	Require(shoot.m_Fire == 2 && shoot.m_TargetX == hook.manual.m_TargetX && shoot.m_TargetY == hook.manual.m_TargetY, "automatic aim on fire edge");
	std::puts("PASS disabled controls, one-run fallback and manual fire");
}

static void CheckHammer()
{
	AvoidFixture f(16);
	auto *local = f.w.GetCharacterById(0);
	local->SetActiveWeapon(WEAPON_HAMMER);
	local->SetWeaponGot(WEAPON_HAMMER,true);
	local->SetWeaponAmmo(WEAPON_HAMMER,10);
	f.Spawn(1,386,561,0,0);
	auto *frozen = f.Spawn(2,380,561,0,0);
	frozen->m_FreezeTime = 100;
	CAutoHammer hammer;
	auto in = f.manual;
	g_Config.m_ClAvoidIgnoreFrozen = 1;
	Require(!hammer.Apply(f.w,0,in,true) && in.m_Fire == 0, "strict frozen overlap");
	g_Config.m_ClAvoidIgnoreFrozen = 0;
	bool allies[MAX_CLIENTS]{};
	allies[2]=true;
	Require(!hammer.Apply(f.w,0,in,true,allies) && in.m_Fire==0,"ally overlap blocks hammer");
	Require(hammer.Apply(f.w,0,in,true) && in.m_Fire == 2, "hammer immediate fire");
	Require(!hammer.Apply(f.w,0,in,true) && in.m_Fire == 2, "no repeat same tick");
	hammer.Reset();
	Require(in.m_Fire == 2, "hammer reset preserves counter");
	g_Config.m_ClAvoidIgnoreFrozen = 1;
	frozen->m_FreezeTime = 0;
	Require(hammer.Apply(f.w,0,in,true) && in.m_Fire == 4, "unfrozen target after reset");
	std::puts("PASS hammer world selection, strict overlap and reset");
}

static void CheckHookAim()
{
	AvoidFixture f(16);
	f.Spawn(1,556,491,0,-6);
	g_Config.m_ClAvoidHookAimFov=90;
	g_Config.m_ClAvoidHookAimPredict=1;
	CHookAim aim;
	auto in=f.manual;
	in.m_Hook=1;
	bool allies[MAX_CLIENTS]{};
	allies[1]=true;
	Require(!aim.Apply(f.w,0,in,true,true,allies),"hook aim excludes ally");
	aim.Reset();
	Require(aim.Apply(f.w,0,in,true,true), "moving target hook aim");
	Require(in.m_TargetY<0 && in.m_Hook==1, "hook direction and manual trigger");
	aim.Reset();
	in=f.manual;
	in.m_Hook=1;
	g_Config.m_ClAvoidHookAimFov=5;
	Require(!aim.Apply(f.w,0,in,true,true) && in.m_TargetY==0, "hook target outside FOV");
	aim.Reset();
	in=f.manual;
	Require(!aim.Apply(f.w,0,in,true,false) && in.m_Hook==0, "never press hook");
	std::puts("PASS hook aim moving target, FOV and manual-only activation");
}

static void CheckLegionGroup()
{
	const int range=g_Config.m_ClAvoidDummyRange;
	g_Config.m_ClAvoidDummyRange=800;
	for(int n=2;n<=dummy_ai::Slots;++n)
	{
		AvoidFixture f(16);
		std::array<int,dummy_ai::Slots> ids;
		ids.fill(-1);
		std::array<bool,dummy_ai::Slots> helpers{};
		std::array<bool,MAX_CLIENTS> allies{};
		std::vector<CDummyAI> bots(n);
		std::array<CNetObj_PlayerInput,dummy_ai::Slots> inputs{};
		CAiBudget budget;
		for(int i=0;i<n;++i)
		{
			if(i)f.Spawn(i,336+i*80,561,0,0)->m_IsLocal=true;
			ids[i]=i;helpers[i]=allies[i]=true;
			inputs[i].m_Fire=2*i+1;
		}
		f.w.GetCharacterById(0)->m_FreezeTime=100;
		if(n>=4)f.w.GetCharacterById(n-1)->m_FreezeTime=100;
		auto assignment=CDummyAI::AssignRescue(f.w,ids,helpers,allies);
		Require(assignment[1]==0,"nearest helper assigned to main");
		if(n>=4)Require(assignment[n-2]==n-1,"second simultaneous rescue");
		for(int tick=0;tick<12;++tick)
		{
			assignment=CDummyAI::AssignRescue(f.w,ids,helpers,allies);
			for(int j=0;j<n;++j)
			{
				const int i=(tick+j)%n;
				inputs[i]=bots[i].Step(f.w,i,0,i?dummy_ai::Guardian:dummy_ai::Hybrid,allies,inputs[i],
					0.025f,&budget,i!=0,false,dummy_ai::Share(.025f,n),assignment[i],120+40*i,&ids);
				Require(inputs[i].m_PlayerFlags==PLAYERFLAG_PLAYING,"valid group input");
				f.w.GetCharacterById(i)->OnDirectInput(&inputs[i]);
			}
			++f.w.m_GameTick;
			for(int i=0;i<n;++i)f.w.GetCharacterById(i)->OnPredictedInput(&inputs[i]);
			f.w.Tick();
		}
		bots[n-1].Reset();
		Require(!bots[n-1].Owned() && bots[0].Owned(),"independent group reset");
		std::printf("PASS Legion physics dummies=%d rotating input order and rescue allocation\n",n-1);
	}
	g_Config.m_ClAvoidDummyRange=range;
}

static void CheckLegionDual()
{
	for(int v=-1;v<=dummy_ai::Slots;++v)for(int b=-1;b<=dummy_ai::Slots;++b)
	{
		Require(dummy_ai::ManualSelected(v,b,dummy_ai::Off,false,false)==(v>=2&&v<dummy_ai::Slots&&v==b),"manual slot isolation");
		Require(!dummy_ai::ManualSelected(v,b,dummy_ai::Hybrid,false,false) && !dummy_ai::ManualSelected(v,b,dummy_ai::Off,true,false) && !dummy_ai::ManualSelected(v,b,dummy_ai::Off,false,true),"manual ownership and pending release gate");
	}
	Require(dummy_ai::MainMode(0)==dummy_ai::Off && dummy_ai::MainMode(1)==dummy_ai::Aggressive &&
		dummy_ai::MainMode(2)==dummy_ai::Hybrid && dummy_ai::MainMode(3)==dummy_ai::Off,"main mode mapping");
	for(int selected=0;selected<2;++selected)
	{
		Require(dummy_ai::ConnectionSlot(selected,false)==selected,"selected physical slot");
		Require(dummy_ai::ConnectionSlot(selected,true)==1-selected,"background physical slot");
	}
	Require(dummy_ai::DualLimit(0.008f)==1300 && dummy_ai::DualLimit(0.016f)==1700 &&
		dummy_ai::DualLimit(0.025f)==1150,"split nominal CPU limit");
	AvoidFixture f(16);
	f.Spawn(1,600,561,0,0);
	std::array<bool,MAX_CLIENTS> allies{};
	allies[0]=allies[1]=true;
	Require(CDummyAI::Select(f.w,0,1,dummy_ai::Aggressive,allies,800)==-1,"main excludes dummy");
	Require(CDummyAI::Select(f.w,1,0,dummy_ai::Aggressive,allies,800)==-1,"dummy excludes main");
	CDummyAI mainBot,dummyBot;
	CAiBudget shared;
	CNetObj_PlayerInput previous{};
	previous.m_Fire=7;
	auto mainOut=mainBot.Step(f.w,0,1,dummy_ai::Hybrid,allies,previous,0.016f,&shared,false,false,1700);
	previous.m_Fire=21;
	auto dummyOut=dummyBot.Step(f.w,1,0,dummy_ai::Guardian,allies,previous,0.016f,&shared,true,false,1700);
	Require(mainBot.Owned()&&dummyBot.Owned(),"independent planner ownership");
	Require(mainOut.m_PlayerFlags==PLAYERFLAG_PLAYING && dummyOut.m_PlayerFlags==PLAYERFLAG_PLAYING,"dual valid inputs");
	Require(mainOut.m_Fire==8 && dummyOut.m_Fire==22,"independent release counters");
	mainBot.Reset();
	Require(!mainBot.Owned()&&dummyBot.Owned(),"one reset leaves other owned");
	// A single main character without a dummy remains a valid planner owner.
	CAiBudget soloBudget;
	previous.m_Fire=11;
	auto solo=mainBot.Step(f.w,0,0,dummy_ai::Aggressive,allies,previous,0.016f,&soloBudget,false,false,1700);
	Require(solo.m_PlayerFlags==PLAYERFLAG_PLAYING && solo.m_Fire==12,"solo main neutral input");
	std::puts("PASS Legion slots, modes, shared budget and independent controllers");
}

static void CheckDummyAI()
{
	AvoidFixture f(16);
	auto *owner=f.w.GetCharacterById(0);
	f.Spawn(1,600,561,0,0);
	auto *other=f.Spawn(2,680,561,0,0);
	std::array<bool,MAX_CLIENTS> allowed{};
	Require(CDummyAI::Select(f.w,1,0,dummy_ai::Guardian,allowed,800)==-1,"guardian no rescue when unfrozen");
	other->m_FreezeTime=100;
	Require(CDummyAI::Select(f.w,1,0,dummy_ai::Guardian,allowed,800)==-1,"guardian ignores unauthorized frozen");
	allowed[2]=true;
	Require(CDummyAI::Select(f.w,1,0,dummy_ai::Guardian,allowed,800)==2,"guardian whitelist rescue");
	owner->m_FreezeTime=100;
	Require(CDummyAI::Select(f.w,1,0,dummy_ai::Guardian,allowed,800)==0,"guardian owner priority");
	other->m_FreezeTime=0;
	Require(CDummyAI::Select(f.w,1,0,dummy_ai::Aggressive,allowed,800)==-1,"aggressive excludes owner and whitelist");
	allowed[2]=false;
	Require(CDummyAI::Select(f.w,1,0,dummy_ai::Aggressive,allowed,800)==2,"aggressive selects nonally");
	owner->m_FreezeTime=0;
	CDummyAI bot;
	CNetObj_PlayerInput previous{};
	g_Config.m_ClAvoidDummyPower=2;
	g_Config.m_ClAvoidDummyCombatHorizon=50;
	g_Config.m_ClAvoidDummyBudget=3000;
	g_Config.m_ClAvoidDummyAutoRescue=1;
	owner->m_FreezeTime=100;
	auto rescueInput=bot.Step(f.w,1,0,dummy_ai::Aggressive,allowed,previous,0.016f);
	Require(rescueInput.m_PlayerFlags==PLAYERFLAG_PLAYING,"aggressive rescue input");
	Require(std::strcmp(bot.Status(),"RESCUE")==0 || std::strcmp(bot.Status(),"DEFEND")==0,"aggressive switches to rescue or defense");
	owner->m_FreezeTime=0;
	allowed[2]=true;
	other->m_FreezeTime=100;
	const int predict=g_Config.m_ClAvoidDummyPredictRescue;
	g_Config.m_ClAvoidDummyPredictRescue=0;
	bot.Step(f.w,1,0,dummy_ai::Guardian,allowed,rescueInput,0.016f);
	Require(std::strcmp(bot.Status(),"RESCUE")==0,"active rescue before owner verification");
	other->m_FreezeTime=0;
	bot.Step(f.w,1,0,dummy_ai::Guardian,allowed,previous,0.016f);
	Require(std::strcmp(bot.Status(),"RETREAT: verify")==0,"verify only after both allies safe");
	g_Config.m_ClAvoidDummyPredictRescue=predict;
	allowed[2]=false;
	std::puts("PASS rescue handoff and recovery verification");
	bot.Reset();
	const auto before=other->GetPos();
	auto out=bot.Step(f.w,1,0,dummy_ai::Aggressive,allowed,previous,0.016f);
	Require(out.m_PlayerFlags==PLAYERFLAG_PLAYING && (out.m_TargetX||out.m_TargetY),"combat input valid");
	auto again=bot.Step(f.w,1,0,dummy_ai::Aggressive,allowed,out,0.016f);
	Require(again.m_Fire==out.m_Fire,"combat same tick fire stable");
	Require(other->GetPos()==before,"combat trials leave real target unchanged");
	bot.Identity(2,"Test");
	auto core=other->GetCore();
	core.m_TriggeredEvents=COREEVENT_AIR_JUMP;
	other->SetCore(core);
	++f.w.m_GameTick;
	g_Config.m_ClAvoidDummyLearning=1;
	CAiBudget shared;
	bot.Step(f.w,1,0,dummy_ai::Aggressive,allowed,previous,0.016f,&shared);
	Require(bot.LastJump(2)==f.w.GameTick(),"physics jump without input");
	Require(shared.Remaining()<3400,"dummy charged");
	const int left=shared.Remaining();
	shared.Begin(f.w.GameTick(),0.016f);
	Require(shared.Remaining()==left,"same tick budget");
	shared.Begin(f.w.GameTick()+1,0.022f);
	Require(shared.Remaining()==2300,"busy frame reset");
	bot.Identity(2,"New");
	Require(bot.LastJump(2)==-1,"slot replacement reset");
	std::puts("PASS physics jump, slot reset and shared accounting");
	bot.Reset();
	std::puts("PASS combat input, same-tick counter and detached simulation");
	std::puts("PASS dummy target selection and guardian authorization");
}

// Observe the exact DDNet world after the last action. Only the diagnostic
// midpoint needs a detached copy, since its original run must continue.
struct FreezeStats
{
	int temporary=0,stable=0,thawed=0,exited=0;
	bool Verify(CGameWorld &w,int id,CNetObj_PlayerInput input)
	{
		auto *target=w.GetCharacterById(id);
		if(!target)return false;
		dummy_ai::FreezeWindow window(dummy_ai::SampleFreeze(*w.Collision(),*target));
		CNetObj_PlayerInput idle{};
		idle.m_PlayerFlags=PLAYERFLAG_PLAYING;
		idle.m_TargetY=-1;
		idle.m_Fire=dummy_ai::Fire(input.m_Fire,false,INPUT_STATE_MASK);
		idle.m_NextWeapon=input.m_NextWeapon;
		idle.m_PrevWeapon=input.m_PrevWeapon;
		for(int tick=0;tick<dummy_ai::FreezeWindow::Duration;++tick)
		{
			auto *self=w.GetCharacterById(1);
			if(!self)break;
			self->OnDirectInput(&idle);
			++w.m_GameTick;
			self->OnPredictedInput(&idle);
			w.Tick();
			target=w.GetCharacterById(id);
			if(!target || target->GameLayerClipped(target->GetPos()))break;
			window.Tick(dummy_ai::SampleFreeze(*w.Collision(),*target));
		}
		temporary+=window.temporary;
		stable+=window.Stable();
		thawed+=window.thawed;
		exited+=window.exited;
		return window.Stable();
	}
	void Print(const char *test) const
	{
		std::printf("FREEZE %s temporary=%d stable180=%d thawed=%d exited=%d\n",test,temporary,stable,thawed,exited);
	}
};

static void CheckFreezeLayers()
{
	for(int tile:{TILE_FREEZE,TILE_DFREEZE,TILE_LFREEZE})
		for(int layer=0;layer<2;++layer)
		{
			AvoidFixture f(16);
			f.Spawn(1,440,561,0,0);
			auto *p=f.Spawn(2,592,561,0,0);
			f.w.m_AvoidTargetId=2;
			for(int y=1;y<18;++y)(layer?f.front:f.tiles)[y*AvoidFixture::W+18].m_Index=tile;
			for(int i=0;i<3;++i){++f.w.m_GameTick;f.w.Tick();}
			const int kind=tile==TILE_FREEZE?dummy_ai::Normal:tile==TILE_DFREEZE?dummy_ai::Deep:dummy_ai::Live;
			const auto sample=dummy_ai::SampleFreeze(f.map,*p);
			Require((sample.state & kind) && sample.zone==kind,"freeze type from DDNet tile");
			FreezeStats stats;
			Require(stats.Verify(f.w,2,f.manual),"sustained freeze on game and front layers");
		}
	std::puts("PASS three freeze types on both layers, 180 physics ticks each");
}

static void TimerBench()
{
	FreezeStats stats;
	int returned=0,unsafe=0,active=0,persistent=0;
	for(int trial=0;trial<80;++trial)
	{
		AvoidFixture f(16);
		f.hammer=true;
		const int side=trial%2?1:-1;
		const int x=592-side*(24+4*((trial/2)%10));
		auto *self=f.Spawn(1,x-side*42,561,0,0);
		auto *target=f.Spawn(2,x,561,0,0);
		const int timer=12+trial/20*10;
		target->m_FreezeTime=timer;
		auto *layer=trial%4<2?f.tiles:f.front;
		for(int y=1;y<18;++y)layer[y*AvoidFixture::W+18].m_Index=TILE_FREEZE;
		f.w.m_AvoidTargetId=2;
		f.w.m_LocalClientId=1;
		self->m_IsLocal=true;
		CDummyAI bot;
		std::array<bool,MAX_CLIENTS> allies{};
		auto select=[&](){return CDummyAI::Select(f.w,1,0,dummy_ai::Aggressive,allies,800);};
		Require(select()==2,"timer target outside freeze");
		allies[2]=true;
		Require(select()==-1,"timer whitelist");
		allies[2]=false;
		const int cell=17*AvoidFixture::W+x/32;
		layer[cell].m_Index=TILE_FREEZE;
		Require(select()==-1,"stable frozen target");
		layer[cell].m_Index=0;
		CNetObj_PlayerInput input{};
		bool acted=false;
		int streak=0;
		for(int tick=0;tick<60;++tick)
		{
			input=bot.Step(f.w,1,0,dummy_ai::Aggressive,allies,input,0.016f);
			if(tick<timer && (input.m_Direction || input.m_Hook || input.m_Fire || input.m_Jump))acted=true;
			self->OnDirectInput(&input);
			++f.w.m_GameTick;
			self->OnPredictedInput(&input);
			f.w.Tick();
			if(self->m_FreezeTime)break;
			streak=dummy_ai::SampleFreeze(f.map,*target).Inside()?streak+1:0;
		}
		active+=acted;
		unsafe+=self->m_FreezeTime!=0;
		returned+=streak>=5 && !self->m_FreezeTime;
		const bool eligible=streak>=5 && !self->m_FreezeTime;
		persistent+=stats.Verify(f.w,2,input) && eligible;
	}
	stats.Print("timer");
	std::printf("BOT timer active=%d/80 inside5=%d/80 unsafe=%d\n",active,returned,unsafe);
	std::printf("BOT timer persistent180=%d/80\n",persistent);
	Require(active>=70 && returned>=60 && persistent>=50 && !unsafe,"timer return regression");
}

template<class Bot> static void MovingBench(const char *version)
{
	for(int style=0;style<6;++style)
	{
		FreezeStats stats;
		int frozen=0,inside=0,unsafe=0,multiple=0;
		for(int trial=0;trial<40;++trial)
		{
			AvoidFixture f(16);
			f.hammer=true;
			auto *self=f.Spawn(1,480,561,0,0);
			auto *target=f.Spawn(2,520+trial*4,561,0,0);
			f.Column(22,TILE_FREEZE);
			f.w.m_AvoidTargetId=2;
			f.w.m_LocalClientId=1;
			self->m_IsLocal=true;
			Bot bot;
			std::array<bool,MAX_CLIENTS> allies{};
			CNetObj_PlayerInput input{};
			for(int tick=0;tick<60;++tick)
			{
				input=bot.Step(f.w,1,0,dummy_ai::Aggressive,allies,input,0.016f);
				if constexpr(std::is_same_v<Bot,CDummyAI>)multiple+=bot.VerifiedBranches()>=3;
				auto opponent=f.manual;
				opponent.m_Direction=style>=4?0:(style==0 && (tick/10)%2?1:-1);
				opponent.m_Jump=(style==1 || style==4) && tick%16==3;
				opponent.m_Hook=(style==2 || style==5) && tick%18<14;
				opponent.m_TargetX=-280;
				opponent.m_TargetY=-240;
				self->OnDirectInput(&input);
				target->OnDirectInput(&opponent);
				++f.w.m_GameTick;
				self->OnPredictedInput(&input);
				target->OnPredictedInput(&opponent);
				f.w.Tick();
				if(self->m_FreezeTime)break;
			}
			unsafe+=self->m_FreezeTime!=0;
			if(!self->m_FreezeTime && target->m_FreezeTime>0)
			{
				++frozen;
				inside+=dummy_ai::SampleFreeze(f.map,*target).Inside();
			}
			if(!self->m_FreezeTime)stats.Verify(f.w,2,input);
		}
		stats.Print("moving");
		if constexpr(std::is_same_v<Bot,CDummyAI>)
		{
			std::printf("MULTI style=%d verified_ticks=%d\n",style,multiple);
			Require(multiple>0,"multi-path validation never completed");
		}
		std::printf("BOT moving %s style=%d frozen=%d/40 inside=%d unsafe=%d\n",version,style,frozen,inside,unsafe);
	}
}

// Diagnostic-only replay: keep the original moving benchmark unchanged.
// Classify observations, not speculative causes. Trace data includes the
// actual outgoing inputs and physics results; no live bot behavior changes.
static void MovingFailureDiagnostics()
{
	const int savedAdaptive=g_Config.m_ClAvoidDummyAdaptive;
	const int savedBudget=g_Config.m_ClAvoidDummyBudget;
	const int savedPower=g_Config.m_ClAvoidDummyPower;
	const int savedRange=g_Config.m_ClAvoidDummyRange;
	g_Config.m_ClAvoidDummyPower=2;
	g_Config.m_ClAvoidDummyRange=800;
	std::puts("DIAG schema=1 style=1,2,3 trial=0..39 variants=baseline180,owner_far60,nonadaptive60");
	std::puts("DIAG trace fields=t,self_x,self_y,self_vx,self_vy,target_x,target_y,target_vx,target_vy,dir,jump,hook,fire,aimx,aimy,target_dir,target_jump,target_hook,actual_hit,self_hooked,target_hooked,self_freeze,target_freeze,inside,branches,status");
	for(int variant=0;variant<3;++variant)
	{
		g_Config.m_ClAvoidDummyAdaptive=variant==2?0:savedAdaptive;
		g_Config.m_ClAvoidDummyBudget=savedBudget;
		const char *name=variant==0?"baseline180":variant==1?"owner_far60":"nonadaptive60";
		const int duration=variant==0?180:60;
		for(int style=1;style<=3;++style)
		{
			FreezeStats checks;
			int wins60=0,winsEnd=0,noContact=0,noHit=0,noFreeze=0,lostFreeze=0,unsafe=0,late=0;
			for(int trial=0;trial<40;++trial)
			{
				AvoidFixture f(16);
				f.hammer=true;
				auto *owner=f.w.GetCharacterById(0);
				auto *self=f.Spawn(1,480,561,0,0);
				auto *target=f.Spawn(2,520+trial*4,561,0,0);
				f.Column(22,TILE_FREEZE);
				if(variant==1)
				{
					auto core=owner->GetCore();
					core.m_Pos=vec2(944,561);core.m_Vel=vec2(0,0);
					owner->SetCore(core);
				}
				f.w.m_AvoidTargetId=2;f.w.m_LocalClientId=1;
				self->m_IsLocal=true;
				CDummyAI bot;
				std::array<bool,MAX_CLIENTS> allies{};
				CNetObj_PlayerInput input{};
				struct Stats
				{
					int ticks=0,near=0,fire=0,hits=0,hook=0,targetHook=0,freeze=0,inside=0,ownerNear=0,verified=0,quick=0;
					int firstNear=-1,firstHit=-1,firstHook=-1,firstFreeze=-1,firstInside=-1;
					float minGap=1e30f,maxX=-1e30f,minX=1e30f;
					bool ownFrozen=false,finalFrozen=false;
				} st,at60;
				// Trace buffered as a vector of small records so printing does
				// not perturb the measured planner between simulated ticks.
				struct Trace
				{
					int tick;
					vec2 selfPos,selfVel,targetPos,targetVel;
					CNetObj_PlayerInput input,opponent;
					int hit,selfHook,targetHook,selfFreeze,targetFreeze,inside,branches;
					const char *status;
				};
				std::vector<Trace> trace;
				trace.reserve(duration);
				for(int tick=0;tick<duration;++tick)
				{
					const int prevFire=input.m_Fire;
					input=bot.Step(f.w,1,0,dummy_ai::Aggressive,allies,input,0.016f);
					auto opponent=f.manual;
					opponent.m_Direction=-1;
					opponent.m_Jump=style==1 && tick%16==3;
					opponent.m_Hook=style==2 && tick%18<14;
					opponent.m_TargetX=-280;opponent.m_TargetY=-240;
					f.w.m_AvoidHammerHit=false;
					self->OnDirectInput(&input);
					target->OnDirectInput(&opponent);
					++f.w.m_GameTick;
					self->OnPredictedInput(&input);
					target->OnPredictedInput(&opponent);
					f.w.Tick();
					const float gap=distance(self->GetPos(),target->GetPos());
					const bool hit=f.w.m_AvoidHammerHit;
					const bool hooked=self->Core()->HookedPlayer()==2;
					const auto sample=dummy_ai::SampleFreeze(f.map,*target);
					const bool inFreeze=sample.Inside();
					const bool frozen=sample.state!=0;
					st.ticks=tick+1;
					st.minGap=std::min(st.minGap,gap);
					st.maxX=std::max(st.maxX,target->GetPos().x);
					st.minX=std::min(st.minX,target->GetPos().x);
					if(gap<63.f){++st.near;if(st.firstNear<0)st.firstNear=tick;}
					if(input.m_Fire!=prevFire)++st.fire;
					if(hit){++st.hits;if(st.firstHit<0)st.firstHit=tick;}
					if(hooked){++st.hook;if(st.firstHook<0)st.firstHook=tick;}
					if(target->Core()->m_HookState==HOOK_GRABBED)++st.targetHook;
					if(frozen){++st.freeze;if(st.firstFreeze<0)st.firstFreeze=tick;}
					if(inFreeze){++st.inside;if(st.firstInside<0)st.firstInside=tick;}
					if(distance(owner->GetPos(),self->GetPos())<80.f || distance(owner->GetPos(),target->GetPos())<80.f)++st.ownerNear;
					st.verified+=bot.VerifiedBranches()>=3;
					st.quick+=std::strcmp(bot.Status(),"ATTACK: quick")==0;
					st.ownFrozen=self->m_FreezeTime!=0;
					st.finalFrozen=false;
					if((tick==59 || tick==duration-1) && !st.ownFrozen && inFreeze)
					{
						CGameWorld snapshot;
						snapshot.CopyWorldAvoid(&f.w);
						st.finalFrozen=checks.Verify(snapshot,2,input);
					}
					if(variant==0)
						trace.push_back({tick,self->GetPos(),self->Core()->m_Vel,target->GetPos(),target->Core()->m_Vel,
							input,opponent,hit,self->Core()->HookedPlayer(),target->Core()->HookedPlayer(),
							self->m_FreezeTime,target->m_FreezeTime,inFreeze,bot.VerifiedBranches(),bot.Status()});
					if(tick==59 || (st.ownFrozen && tick<59))at60=st;
					if(st.ownFrozen)break;
				}
				const bool ok60=!at60.ownFrozen && at60.finalFrozen;
				const bool okEnd=!st.ownFrozen && st.finalFrozen;
				wins60+=ok60;winsEnd+=okEnd;late+=!ok60 && okEnd;
				const char *category="SUCCESS";
				if(at60.ownFrozen){category="SELF_FROZEN";++unsafe;}
				else if(!ok60)
				{
					if(at60.freeze){category="FREEZE_NOT_SUSTAINED";++lostFreeze;}
					else if(!at60.near && !at60.hook && !at60.hits){category="NO_CONTACT";++noContact;}
					else if(!at60.hits){category="CONTACT_NO_HAMMER_HIT";++noHit;}
					else {category="HAMMER_HIT_NO_FREEZE";++noFreeze;}
				}
				std::printf("DIAG case variant=%s style=%d trial=%d category=%s ticks=%d gap=%.1f x_min=%.1f x_max=%.1f near=%d fire_changes=%d hits=%d hook_ticks=%d opponent_grab_ticks=%d freeze_ticks=%d inside_ticks=%d owner_near=%d verified=%d quick=%d first_near=%d first_hit=%d first_hook=%d first_freeze=%d first_inside=%d final60=%d final%d=%d\n",
					name,style,trial,category,at60.ticks,at60.minGap,at60.minX,at60.maxX,at60.near,at60.fire,at60.hits,at60.hook,at60.targetHook,at60.freeze,at60.inside,at60.ownerNear,at60.verified,at60.quick,at60.firstNear,at60.firstHit,at60.firstHook,at60.firstFreeze,at60.firstInside,ok60,duration,okEnd);
				if(variant==0 && !ok60)
				{
					for(const auto &tr:trace)
						std::printf("DIAG tick %d %d %d,%.1f,%.1f,%.2f,%.2f,%.1f,%.1f,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%s\n",
							style,trial,tr.tick,tr.selfPos.x,tr.selfPos.y,tr.selfVel.x,tr.selfVel.y,tr.targetPos.x,tr.targetPos.y,tr.targetVel.x,tr.targetVel.y,
							tr.input.m_Direction,tr.input.m_Jump,tr.input.m_Hook,tr.input.m_Fire,tr.input.m_TargetX,tr.input.m_TargetY,
							tr.opponent.m_Direction,tr.opponent.m_Jump,tr.opponent.m_Hook,tr.hit,tr.selfHook,tr.targetHook,tr.selfFreeze,tr.targetFreeze,tr.inside,tr.branches,tr.status);
				}
			}
			std::printf("DIAG summary variant=%s style=%d wins60=%d/40 wins_end=%d/40 late=%d self_freeze=%d no_contact=%d no_hit=%d hit_no_freeze=%d lost_freeze=%d\n",
				name,style,wins60,winsEnd,late,unsafe,noContact,noHit,noFreeze,lostFreeze);
			Require(wins60+unsafe+noContact+noHit+noFreeze+lostFreeze==40,"diagnostic classification completeness");
		}
	}
	g_Config.m_ClAvoidDummyAdaptive=savedAdaptive;
	g_Config.m_ClAvoidDummyBudget=savedBudget;
	g_Config.m_ClAvoidDummyPower=savedPower;
	g_Config.m_ClAvoidDummyRange=savedRange;
}

template<class Bot,class Hold>
static void BotBench(const char *version)
{
	g_Config.m_ClAvoidDummyCombo=1;
	g_Config.m_ClAvoidDummyRange=800;
	g_Config.m_ClAvoidDummyBudget=3000;
	g_Config.m_ClAvoidDummyPower=2;
	std::printf("BOT version=%s\n",version);
	using Clock=std::chrono::steady_clock;
	std::vector<double> samples;
	auto report=[&](const char *name){
		std::sort(samples.begin(),samples.end());
		double sum=0;
		for(double us:samples)sum+=us;
		const size_t n=samples.size();
		std::printf("COST %s %s n=%zu mean_us=%.2f p95=%.2f p99=%.2f\n",version,name,n,sum/n,samples[(n*95-1)/100],samples[(n*99-1)/100]);
		samples.clear();
	};
	for(int mode:{dummy_ai::Guardian,dummy_ai::Aggressive})
	{
		FreezeStats stats;
		int early=0,wins=0,unsafe=0,contacts=0,hits=0,crossed=0;
		for(int trial=0;trial<400;++trial)
		{
			AvoidFixture f(16);
			f.hammer=true;
			const bool rescue=mode==dummy_ai::Guardian;
			const int gap=32+4*(trial%40);
			const int vx=trial/40-5;
			auto *self=f.Spawn(1,rescue?336+gap:480,561,vx,0);
			auto *target=rescue?f.w.GetCharacterById(0):f.Spawn(2,480+gap,561,0,0);
			if(rescue)target->m_FreezeTime=100;
			else f.Column(22,TILE_FREEZE);
			f.w.m_AvoidTargetId=target->GetCid();
			f.w.m_LocalClientId=1;
			self->m_IsLocal=true;
			Bot bot;
			std::array<bool,MAX_CLIENTS> allies{};
			CNetObj_PlayerInput input{};
			bool touched=false,hit=false,cross=false;
			for(int tick=0;tick<(rescue?24:60);++tick)
			{
				const auto start=Clock::now();
				input=bot.Step(f.w,1,0,mode,allies,input,0.016f);
				samples.push_back(std::chrono::duration<double,std::micro>(Clock::now()-start).count());
				self->OnDirectInput(&input);
				++f.w.m_GameTick;
				self->OnPredictedInput(&input);
				f.w.Tick();
				hit|=f.w.m_AvoidHammerHit;
				cross|=target->GetPos().x>=704.f;
				touched|=self->Core()->HookedPlayer()==target->GetCid() || f.w.m_AvoidHammerHit;
				if(self->m_FreezeTime)break;
				if(tick==23 && target->m_FreezeTime>0)++early;
			}
			hits+=hit;crossed+=cross;
			contacts+=touched;
			unsafe+=self->m_FreezeTime!=0;
			wins+=!self->m_FreezeTime && (rescue?target->m_FreezeTime==0:stats.Verify(f.w,2,input));
		}
		if(mode==dummy_ai::Aggressive)stats.Print("attack");
		report(mode==dummy_ai::Aggressive?"attack":"rescue");
		if(mode==dummy_ai::Aggressive)std::printf("BOT aggressive24=%d/400\n",early);
		std::printf("BOT hammer=%d reached_strip=%d\n",hits,crossed);
		std::printf("BOT %s wins=%d/400 contacts=%d unsafe=%d\n",mode==dummy_ai::Guardian?"guardian":"aggressive",wins,contacts,unsafe);
	}
	double error=0;
	int near=0;
	for(int trial=0;trial<200;++trial)
	{
		AvoidFixture f(16);
		f.Row(5,TILE_SOLID);
		auto *p=f.w.GetCharacterById(0);
		auto core=p->GetCore();
		core.m_Pos=vec2(336.f,320.f+trial%20*5.f);
		core.m_Vel=vec2(trial/20-5.f,3.f);
		p->SetCore(core);
		const float height=core.m_Pos.y;
		Hold hold;
		for(int tick=0;tick<24;++tick)
		{
			auto input=f.manual;
			const auto start=Clock::now();
			hold.Apply(f.w,0,input,true,true);
			samples.push_back(std::chrono::duration<double,std::micro>(Clock::now()-start).count());
			p->OnDirectInput(&input);
			++f.w.m_GameTick;
			p->OnPredictedInput(&input);
			f.w.Tick();
		}
		const float drift=std::abs(p->Core()->m_Pos.y-height);
		error+=drift;
		near+=drift<=16.f;
	}
	report("hold");
	std::printf("BOT hold within16=%d/200 mean_final_y_error=%.2f\n",near,error/200);
}

// The same isolated fixture and per-controller cap for each historical core.
// The active-count label here emulates the share, not actual network peers.
template<class Bot> static void LegionSliceBench(const char *version)
{
	for(float frame:{0.016f,0.025f})
	for(int active=1;active<=dummy_ai::Slots;++active)
	{
		constexpr int Trials=40;
		const int cap=dummy_ai::Share(frame,active);
		int stable=0,unsafe=0,hit=0,strip=0,idleTicks=0,budgetTicks=0,totalTicks=0;
		double cpu=0;
		for(int trial=0;trial<Trials;++trial)
		{
			AvoidFixture f(16);
			f.hammer=true;
			auto *self=f.Spawn(1,480,561,trial%10-5,0);
			auto *target=f.Spawn(2,512+4*trial,561,0,0);
			f.Column(22,TILE_FREEZE);
			f.w.m_AvoidTargetId=2;f.w.m_LocalClientId=1;self->m_IsLocal=true;
			Bot bot;CAiBudget ledger;ledger.SetBenchSlice(cap);
			std::array<bool,MAX_CLIENTS> allies{};allies[0]=true;
			CNetObj_PlayerInput input{};
			bool touched=false,crossed=false;
			for(int tick=0;tick<60;++tick)
			{
				const auto start=std::chrono::steady_clock::now();
				const int fire=input.m_Fire;
				input=bot.Step(f.w,1,0,dummy_ai::Aggressive,allies,input,frame,&ledger);
				cpu+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
				++totalTicks;
				idleTicks+=!input.m_Direction && !input.m_Jump && !input.m_Hook && input.m_Fire==fire;
				budgetTicks+=std::strstr(bot.Status(),"budget")!=nullptr;
				self->OnDirectInput(&input);
				++f.w.m_GameTick;
				self->OnPredictedInput(&input);f.w.Tick();
				touched|=f.w.m_AvoidHammerHit;crossed|=target->GetPos().x>=704.f;
				if(self->m_FreezeTime)break;
			}
			hit+=touched;strip+=crossed;unsafe+=self->m_FreezeTime!=0;
			FreezeStats stats;
			stable+=!self->m_FreezeTime && stats.Verify(f.w,2,input);
		}
		std::printf("LEGION_SLICE version=%s frame_ms=%.0f active=%d cap_us=%d stable=%d/%d hit=%d strip=%d unsafe=%d idle=%d budget=%d ticks=%d mean_us=%.2f\n",
			version,frame*1000.f,active,cap,stable,Trials,hit,strip,unsafe,idleTicks,budgetTicks,totalTicks,cpu/std::max(1,totalTicks));
	}
}

// Actual multiple controllers and a single ledger in the same detached world.
// Only authorized allies; no rescue/follow diversion, so this measures combat
// planning and resource contention. Five active includes the main character.
template<class Bot> static void LegionCombatGroupBench(const char *version)
{
	for(int active=1;active<=dummy_ai::Slots;++active)
	{
		constexpr int Trials=16;
		constexpr float Frame=0.016f;
		const int cap=dummy_ai::Share(Frame,active);
		int stable=0,unsafe=0,hit=0,strip=0,idleTicks=0,budgetTicks=0,totalTicks=0;
		double cpu=0;
		for(int trial=0;trial<Trials;++trial)
		{
			AvoidFixture f(16);f.hammer=true;
			const int first=active==5?0:1;
			std::vector<Bot> bots(active);
			std::array<int,dummy_ai::Slots> ids{};ids.fill(-1);
			std::array<CNetObj_PlayerInput,dummy_ai::Slots> inputs{};
			std::array<bool,MAX_CLIENTS> allies{};allies[0]=true;
			for(int i=0;i<active;++i)
			{
				const int id=first+i;ids[i]=id;allies[id]=true;
				if(id!=0)f.Spawn(id,480-36*i,561,0,0)->m_IsLocal=true;
			}
			auto *target=f.Spawn(7,520+trial*8,561,0,0);
			f.Column(22,TILE_FREEZE);
			f.w.m_AvoidTargetId=7;f.w.m_LocalClientId=first;
			CAiBudget ledger;ledger.SetBenchSlice(cap);
			bool touched=false,crossed=false,failed=false;
			for(int tick=0;tick<60;++tick)
			{
				// Rotate evaluation order and calculate all inputs before applying any.
				ledger.Begin(f.w.GameTick(),Frame,false);
				for(int j=0;j<active;++j)
				{
					const int i=(tick+j)%active;
					const int fire=inputs[i].m_Fire;
					const auto start=std::chrono::steady_clock::now();
					inputs[i]=bots[i].Step(f.w,ids[i],0,dummy_ai::Aggressive,allies,inputs[i],Frame,&ledger);
					cpu+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
					++totalTicks;
					idleTicks+=!inputs[i].m_Direction && !inputs[i].m_Jump && !inputs[i].m_Hook && inputs[i].m_Fire==fire;
					budgetTicks+=std::strstr(bots[i].Status(),"budget")!=nullptr;
				}
				for(int i=0;i<active;++i)f.w.GetCharacterById(ids[i])->OnDirectInput(&inputs[i]);
				++f.w.m_GameTick;
				for(int i=0;i<active;++i)f.w.GetCharacterById(ids[i])->OnPredictedInput(&inputs[i]);
				f.w.Tick();
				touched|=f.w.m_AvoidHammerHit;crossed|=target->GetPos().x>=704.f;
				for(int i=0;i<active;++i)failed|=f.w.GetCharacterById(ids[i])->m_FreezeTime!=0;
				if(failed)break;
			}
			hit+=touched;strip+=crossed;unsafe+=failed;
			dummy_ai::FreezeWindow window(dummy_ai::SampleFreeze(f.map,*target));
			for(int i=0;i<active;++i)
			{
				auto &in=inputs[i];
				in.m_Direction=in.m_Jump=in.m_Hook=0;
				in.m_Fire=dummy_ai::Fire(in.m_Fire,false,INPUT_STATE_MASK);
			}
			for(int tick=0;tick<dummy_ai::FreezeWindow::Duration;++tick)
			{
				for(int i=0;i<active;++i)f.w.GetCharacterById(ids[i])->OnDirectInput(&inputs[i]);
				++f.w.m_GameTick;
				for(int i=0;i<active;++i)f.w.GetCharacterById(ids[i])->OnPredictedInput(&inputs[i]);
				f.w.Tick();
				window.Tick(dummy_ai::SampleFreeze(f.map,*target));
			}
			stable+=!failed && window.Stable();
		}
		std::printf("LEGION_GROUP_COMBAT version=%s active=%d cap_us=%d stable=%d/%d hit=%d strip=%d unsafe=%d idle=%d budget=%d ticks=%d mean_us=%.2f\n",
			version,active,cap,stable,Trials,hit,strip,unsafe,idleTicks,budgetTicks,totalTicks,cpu/std::max(1,totalTicks));
	}
}

static void CheckSharedBudget()
{
	AvoidFixture f(16);
	f.Row(7,TILE_SOLID);
	f.hammer=true;
	f.Spawn(1,480,561,0,0);
	f.Spawn(2,560,561,0,0);
	f.Column(22,TILE_FREEZE);
	CAiBudget budget;
	CAvoid avoid;
	CAirHold hold;
	CDummyAI bot;
	std::array<bool,MAX_CLIENTS> allies{};
	CNetObj_PlayerInput dummy{};
	g_Config.m_ClAvoid=1;
	g_Config.m_ClAvoidMode=3;
	g_Config.m_ClAvoidDummyMode=dummy_ai::Aggressive;
	g_Config.m_ClAvoidAirHold=1;
	for(float frame:{0.008f,0.016f,0.025f})
	{
		int peak=0,over=0,held=0;
		for(int tick=0;tick<80;++tick)
		{
			++f.w.m_GameTick;
			auto input=f.manual;
			budget.Begin(f.w.GameTick(),frame);
			const int cap=budget.Remaining();
			const auto start=std::chrono::steady_clock::now();
			const bool applied=avoid.Override(f.w,0,input,0,frame,false,&budget);
			const int afterAvoid=budget.Remaining();
			held+=hold.Apply(f.w,0,input,true,!applied,0,&budget,frame);
			const int afterHold=budget.Remaining();
			dummy=bot.Step(f.w,1,0,dummy_ai::Aggressive,allies,dummy,frame,&budget);
			Require(cap>=afterAvoid && afterAvoid>=afterHold && afterHold>=budget.Remaining(),"shared tick charge order");
			const int elapsed=(int)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
			peak=std::max(peak,elapsed);
			over+=elapsed>cap+100;
		}
		Require(held>0,"shared hold active");
		std::printf("SHARED frame_ms=%.1f peak_us=%d over100us=%d/80 hold=%d %s\n",frame*1000,peak,over,held,budget.Line());
	}
}

int AvoidBench()
{
	const char *names[] = {"fall","speed","corridor","surrounded","jumps","ceiling","pull","multi","hammer","push","death","speedup","teleport","tuning","lead10","drop3","long","manual","deep","live","parallel","release","edgePull","edgeWalk","heldCeiling","drag150","releaseDrag","hitEarly","hitLate","hitStagger","edgeLeft","aimJitter","gap8","gap12","releaseInput","coastRight","coastLeft","pullRelease","returnHome","cancelReturn","returnOff","splitPull","splitStrong","reversePair","sameTick","spread","latePair","pullHit","pushLeft","pinch","noHazard","mirrorPair","mirrorEarly","mirrorLate","mirrorStagger","slot","slotLeft","slotRight","swingRight","swingLeft","between","safeHook","fastRight","fastLeft"};
	g_Config.m_SvFreezeDelay = 3;
	g_Config.m_SvTeam = 0;
	CheckControls();
	CheckHammer();
	CheckHookAim();
	CheckDummyAI();
	CheckLegionDual();
	CheckLegionGroup();
	CheckFreezeLayers();
	AvoidFixture(16).VerifyInput();
	AvoidFixture(16).VerifyDefense();
	{
		AvoidFixture f(16);
		CAirHold hold;
		auto in=f.manual;
		Require(!hold.Apply(f.w,0,in,false,true),"air hold disabled");
		const auto before=f.w.GetCharacterById(0)->GetPos();
		hold.Apply(f.w,0,in,true,true);
		const float savedY=hold.Goal().y;
		hold.Apply(f.w,0,in,true,true,1);
		Require(hold.Active() && hold.Goal().x>before.x && hold.Goal().y==savedY,"hold moves horizontally without cancelling");
		hold.Apply(f.w,0,in,true,true,-1);
		Require(hold.Active() && hold.Goal().x<before.x && hold.Goal().y==savedY,"hold reverses on same tick");
		hold.Apply(f.w,0,in,true,true,0);
		Require(hold.Active() && hold.Goal().x==before.x,"hold stops at new horizontal point");
		Require(f.w.GetCharacterById(0)->GetPos()==before,"air hold detached simulation");
		Require(!hold.Apply(f.w,0,in,false,true),"air hold toggle off");
		Require(!hold.Apply(f.w,-1,in,true,true),"air hold missing character");
		auto *local=f.w.GetCharacterById(0);
		auto core=local->GetCore();
		core.m_Pos=vec2(336.f,320.f);core.m_Vel=vec2(0,0);
		local->SetCore(core);
		for(int y=9;y<=11;++y)f.tiles[y*AvoidFixture::W+12].m_Index=TILE_SOLID;
		g_Config.m_ClAvoidAirHoldClimb=1;
		hold.Apply(f.w,0,in,true,true,1);
		Require(hold.Active() && hold.Climbing() && hold.Goal().y<320.f,"hold raises target above a forward wall");
		g_Config.m_ClAvoidAirHoldClimb=0;
		hold.Apply(f.w,0,in,true,true,1);
		Require(!hold.Climbing() && hold.Goal().y==320.f,"disable climb during ascent");
		g_Config.m_ClAvoidAirHoldClimb=1;
		hold.Reset();
		std::puts("PASS air hold glide, same-tick reversal, climb goal and isolated world");
	}
	// Opt-in priority holds actual outgoing input and preserves manual aim.
	{
#include "defaults.h"
		g_Config.m_ClAvoid=1;
		g_Config.m_ClAvoidManualHookPriority=1;
		g_Config.m_ClAvoidMode=4;
		for(int scenario : {0, 5, 6, 8, 24, 58})
		{
			AvoidFixture f(scenario);
			auto *local=f.w.GetCharacterById(0);
			const auto pos=local->GetPos();
			auto *peer=f.Spawn(10,(int)pos.x+96,(int)pos.y,0,0);
			auto core=local->GetCore();
			core.m_HookState=HOOK_GRABBED;
			core.m_HookPos=peer->GetPos();
			core.m_HookDir=vec2(1,0);
			core.SetHookedPlayer(10);
			local->SetCore(core);
			Require(avoid::PlayerHookPriority(true,1,local->Core()->m_HookState==HOOK_GRABBED,
				local->Core()->HookedPlayer(),0),"player attachment activates priority");
			CAvoid planner;
			auto in=f.manual;
			in.m_Hook=1;
			const int x=in.m_TargetX,y=in.m_TargetY;
			planner.Override(f.w,0,in);
			Require(in.m_Hook==1 && in.m_TargetX==x && in.m_TargetY==y,
				"manual hook priority preserves actual input");
		}
		g_Config.m_ClAvoidManualHookPriority=0;
		std::puts("PASS player-only hook priority in prediction world");
	}
	for(int variant = 0; variant < 3; ++variant)
	{
		std::vector<double> timings, idle;
		int saves = 0, threats = 0, falseActions = 0, safeTicks = 0, regressions = 0;
		static float previousX[64]{};
		static bool baseline[64]{}, previousLost[64]{};
		int lostWins=0;
		for(int s = 0; s < 64; ++s)
		{
#include "defaults.h"
			g_Config.m_ClAvoid = 1;
			AvoidFixture f(s);
			CAvoid advanced;
			CLegacy previous;
			int n = 0, changes = 0, jumps = 0, hooks = 0, ground = 0, air = 0;
			bool teleported = false;
			int hits = 0, returning = 0, attached = 0, simultaneous = 0;
			float maxX = 0, minX = f.w.GetCharacterById(0)->Core()->m_Pos.x;
			int transitions = 0, reversals = 0, lastDir = 0;
			CNetObj_PlayerInput sent = f.manual;
			for(; n < f.duration && !f.Lost(); ++n)
			{
				auto in = f.manual;
				if(s == 39 && n >= 14) in.m_Direction = -1;
				if(s == 34 && n >= 12) in.m_Direction = -1;
				if(s == 31 || s == 30) in.m_TargetY = (n*13)%17 - 8;
				if(s == 16) in.m_Direction = (n/40)%2 ? 1 : -1;
				auto &world = f.w;
				auto *p = world.GetCharacterById(0);
				const auto before = p->Core()->m_Pos;
				maxX = std::max(maxX, before.x);
				const auto velocity = p->Core()->m_Vel;
				auto *peer = world.GetCharacterById(1);
				const vec2 other = peer ? peer->Core()->m_Vel : vec2(0,0);
				int connected = 0;
				for(int id : {1,2})
				{
					auto *q = world.GetCharacterById(id);
					if(q && q->Core()->HookedPlayer()==0) ++connected;
				}
				attached += connected > 0;
				simultaneous += connected > 1;
				auto start = std::chrono::steady_clock::now();
				bool changed = variant == 1 ? previous.Override(world, 0, in, f.lead) :
					variant == 2 && advanced.Override(world, 0, in, f.lead);
				auto elapsed = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now()-start).count();
				if(variant) (s == 16 || s == 17 || s == 20 || s == 31 ? idle : timings).push_back(elapsed);
				Require(world.m_GameTick == 500+n && world.m_pChild == nullptr && !p->m_pChild &&
					p->Core()->m_Pos == before && p->Core()->m_Vel == velocity &&
					(!peer || (peer->Core()->m_Vel == other && !peer->m_pChild)), "source isolation");
				if(f.hammer && variant == 2)
					std::printf("TRACE %s n=%d pos=%.0f,%.0f vy=%.2f d=%d hook=%d aim=%d,%d state=%d %s\n",
						names[s], n, before.x, before.y, velocity.y, in.m_Direction, in.m_Hook,
						in.m_TargetX, in.m_TargetY, (int)p->Core()->m_HookState, advanced.Status());
				if(variant == 2 && (s == 8 || s == 6 || s == 0) && n < 3)
					std::printf("WORK %s %d %s\n", names[s], n, advanced.Performance());
				if(s == 34 && n >= 12 && variant == 2) Require(!changed, "control return");
				if(s == 22 && variant == 2)
					std::printf("HOLD %d x=%.0f vel=%.2f d=%d hook=%d %s\n", n, before.x, velocity.x, in.m_Direction, in.m_Hook, advanced.Status());
				if(variant == 2 && std::strstr(advanced.Status(),"| return |")) ++returning;
				if(variant == 2 && s == 39 && n >= 14) Require(!changed, "manual return cancellation");
				if(changed) ++changes;
				if(s == 16 || s == 17 || s == 20 || s == 31) { ++safeTicks; falseActions += changed; }
				if(!f.loss || n%3 != 2)
				{
					jumps += in.m_Jump && !sent.m_Jump;
					hooks += in.m_Hook && !sent.m_Hook;
					transitions += sent.m_Direction != in.m_Direction;
					if(in.m_Direction)
					{
						reversals += lastDir * in.m_Direction < 0;
						lastDir = in.m_Direction;
					}
					sent = in;
				}
				world.m_AvoidHammerHit = false;
				p->OnDirectInput(&sent);
				if(s == 47)
				{
					auto *q = world.GetCharacterById(3);
					auto drag = q->AvoidInput();
					drag.m_Hook = n < 10;
					q->OnPredictedInput(&drag);
				}
				if(s == 25 || s == 26 || (s >= 37 && s <= 42))
				{
					auto pull = peer->AvoidInput();
					pull.m_Hook = s == 25 || n < (s == 37 ? 30 : s==42 ? 20 : 13);
					if(s == 41 || s == 42)
					{
						auto *q = world.GetCharacterById(2);
						auto alt = q->AvoidInput();
						alt.m_Hook = n < (s==41 ? 6 : 28);
						alt.m_Direction = n < 10 ? -1 : 0;
						q->OnPredictedInput(&alt);
					}
					pull.m_Direction = n < 12 ? 1 : 0;
					peer->OnPredictedInput(&pull);
				}
				if(f.hammer)
				{
					for(int id = 1; id <= 2; ++id)
					{
						auto *q = world.GetCharacterById(id);
						auto hit = q->AvoidInput();
						hit.m_TargetX = (int)(before.x-q->Core()->m_Pos.x);
						hit.m_TargetY = (int)(before.y-q->Core()->m_Pos.y);
						const int first = s == 46 ? 8 : s == 45 ? 3 : (s == 27 || s == 52) ? 0 : (s == 28 || s == 53) ? 5 : (s == 29 || s == 54) ? 2 : 1;
						const int gap = s == 44 ? 0 : s == 45 ? 9 : s == 46 ? 6 : (s == 27 || s == 52) ? 2 : (s == 28 || s == 53) ? 4 : (s == 29 || s == 54) ? 7 : 3;
						const int t = n - first - (s==43 ? 2-id : id-1)*gap;
						const bool fire = t == 0 || t == 16;
						hit.m_Fire = (q->AvoidFire() + ((q->AvoidFire() & 1) != (int)fire)) & INPUT_STATE_MASK;
						q->OnDirectInput(&hit);
						q->OnPredictedInput(&hit);
					}
				}
				++world.m_GameTick;
				p->OnPredictedInput(&sent);
				world.Tick();
				minX = std::min(minX, p->Core()->m_Pos.x);
				ground += !!(p->Core()->m_TriggeredEvents & COREEVENT_GROUND_JUMP);
				air += !!(p->Core()->m_TriggeredEvents & COREEVENT_AIR_JUMP);
				teleported |= world.m_AvoidTeleport;
				hits += world.m_AvoidHammerHit;
			}
			const bool lost = f.Lost();
			if(variant == 1) previousLost[s] = lost;
			if(variant == 2 && lost && !previousLost[s])
			{
				++lostWins;
				std::printf("REGRESSION %s\n", names[s]);
			}
			if(!variant)
			{
				baseline[s] = lost;
				if(s == 12) Require(teleported, "teleport not reached");
				if(s == 1 || s == 2 || s == 4 || s == 10 || s == 11 || s == 18 || s == 19)
					Require(lost, "missing baseline hazard");
			}
			if(s >= 20) std::printf("EDGE %d %s maxX=%.2f endX=%.2f\n", variant, names[s], maxX, f.w.GetCharacterById(0)->Core()->m_Pos.x);
			if(variant == 1) previousX[s] = f.w.GetCharacterById(0)->Core()->m_Pos.x;
			if(variant == 2 && (s == 22 || s == 26 || s == 37))
			{
				const float initial = s == 22 ? 347.f : 336.f;
				const float offset = std::abs(initial - f.w.GetCharacterById(0)->Core()->m_Pos.x);
				if(offset > std::abs(initial-previousX[s])) ++lostWins;
			}
			if(attached || s>=38)
				std::printf("PULL %d %s connected=%d simultaneous=%d returning=%d end=%.0f\n",
					variant,names[s],attached,simultaneous,returning,f.w.GetCharacterById(0)->Core()->m_Pos.x);
			if(variant == 2 && s==40) Require(!returning, "disabled auto return");
			if(variant == 2 && s>=41 && s<=42) Require(simultaneous>0, "no competing pull");
			if(s == 61 && variant == 2) Require(!changes && !lost, "unnecessary hook change");
			if(s>=55 && s<=57 && !variant) Require(lost,"missing narrow hook threat");
			if(s == 50 && variant == 2) Require(!changes && !lost, "unnecessary reaction in open area");
			if(s == 30 && variant == 2) Require(!lost && f.w.GetCharacterById(0)->Core()->m_Pos.x == 321, "left gap");
			if(s == 32 && variant == 2) Require(!lost && maxX <= 346 && maxX >= 340, "target gap 8");
			if(s == 33 && variant == 2) Require(!lost && maxX <= 342 && maxX >= 337, "target gap 12");
			if(s == 23 && variant == 2)
				Require(!lost && maxX >= 342 && f.w.GetCharacterById(0)->Core()->m_Pos.x >= 342, "edge approach and hold");
			if(f.hammer) std::printf("HAMMER %d ticks_with_hit=%d\n", variant, hits);
			if(s == 4 && variant == 2 && !lost) Require(ground && air, "missing double jump");
			if(s == 5 && variant == 2 && !lost) Require(hooks && !jumps, "missing hook");
			threats += baseline[s];
			saves += baseline[s] && !lost;
			regressions += !baseline[s] && lost;
			std::printf("STEER %d %s minX=%.0f changes=%d reversals=%d finalX=%.0f\n", variant, names[s], minX, transitions, reversals, f.w.GetCharacterById(0)->Core()->m_Pos.x);
			std::printf("CASE %d %s ticks=%d lost=%d overrides=%d jumps=%d hooks=%d ground=%d air=%d\n", variant, names[s], n, (int)lost, changes, jumps, hooks, ground, air);
		}
		std::printf("RESULT %d saved=%d/%d regressions=%d false=%d/%d\n", variant, saves, threats, regressions, falseActions, safeTicks);
		for(auto *times : {&timings, &idle})
		{
			if(times->empty()) continue;
			std::sort(times->begin(), times->end());
			double total = 0;
			for(auto v : *times) total += v;
			std::printf("PERF %d %s n=%zu mean_us=%.2f p95=%.2f p99=%.2f\n", variant, times == &idle ? "safe" : "cases", times->size(),
				total/times->size(), (*times)[(times->size()*95-1)/100], (*times)[(times->size()*99-1)/100]);
		}
		if(variant == 2) Require(saves >= 51 && !lostWins && !regressions && !falseActions, "rescue and safe manual regression");
	}
	g_Config.m_ClAvoidDummyAdaptive=1;
	BotBench<CDummyAI49,CAirHold49>("49");
	BotBench<CDummyAI66,CAirHold>("66");
	BotBench<CDummyAI,CAirHold>("current");
	TimerBench();
	MovingBench<CDummyAI49>("49");
	MovingBench<CDummyAI66>("66");
	MovingBench<CDummyAI>("current");
	MovingFailureDiagnostics();
	CheckSharedBudget();
#include "defaults.h"
	g_Config.m_ClAvoidDummyPower=2;
	g_Config.m_ClAvoidDummyBudget=3000;
	g_Config.m_ClAvoidDummyAutoRescue=0;
	g_Config.m_ClAvoidDummyAdaptive=1;
	LegionSliceBench<CDummyAI49>("49");
	LegionSliceBench<CDummyAI51>("51");
	LegionSliceBench<CDummyAI>("current");
	LegionCombatGroupBench<CDummyAI49>("49");
	LegionCombatGroupBench<CDummyAI51>("51");
	LegionCombatGroupBench<CDummyAI>("current");
	return 0;
}
