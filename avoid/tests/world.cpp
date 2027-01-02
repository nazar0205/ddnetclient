// Only this translation unit exposes the offline parameter sweep.
#include <cstdlib>
#define LEGION_OFFLINE_SEARCH
[[maybe_unused]] static int LegionProbeLead()
{
	const char *raw=std::getenv("LEGION_PROBE_LEAD");
	const int n=raw?std::atoi(raw):4;
	return n>=2 && n<=8?n:4;
}
#include <game/client/avoid/avoid.h>
#include <game/client/avoid/hammer.h>
#include <game/client/avoid/hook_aim.h>
#include <game/client/avoid/dummy_ai.h>
#include <game/client/avoid/air_hold.h>
#include <game/client/avoid/dummy_ai_47.h>
#include <game/client/avoid/baseline75.h>
#include <game/client/avoid/air_hold_47.h>
#include <game/mapbugs.h>
#include "legacy.h"
#include <cstdlib>
#include <cstring>
#include <vector>

static void Require(bool ok, const char *what)
{
	if(!ok) { std::fprintf(stderr, "FAILED %s\n", what); std::exit(1); }
}
class AvoidFixture
{
public:
	// The Build 97 selector projects constant velocity. Exercise its
	// extrapolation and the new timer-aware forecast on the same input.
	template<class Bot>
	vec2 ThawForecast(CCharacter &p,int ticks)
	{
		if constexpr(requires { Bot::AfterThaw(map,p,ticks); })
			return Bot::AfterThaw(map,p,ticks);
		else
			return p.GetPos()+p.Core()->m_Vel*float(ticks);
	}
	template<class Planner>
	void Evidence()
	{
		auto *p=w.GetCharacterById(0);
		g_Config.m_ClAvoidAntiPush=1;
		typename Planner::Impulses history;
		history.id=0;history.tick=499;history.pos=p->GetPos();
		history.vel=p->Core()->m_Vel-vec2(4,0);
		history.Observe(*p,500);
		history.tick=503;
		const bool repeat=history.Observe(*p,504);
		history.tick=504;
		history.Observe(*p,504);
		const bool duplicate=history.period==4 && history.last==504;
		history.pos.x+=6.f;
		history.Observe(*p,505);
		const bool correction=history.period==4 && history.last==504;
		g_Config.m_ClAvoidAntiPull=g_Config.m_ClAvoidAntiPush=g_Config.m_ClAvoidAntiHammer=0;
		const bool mixed=Planner::Enabled(Planner::Freeze|Planner::Pull|Planner::Push|Planner::Hammer);
		history.Observe(*p,506);
		Require(!history.period,"Anti-Push switch resets the cadence");
		std::printf("LAB5 evidence repeat=%d duplicate=%d correction=%d mixed=%d\n",repeat,duplicate,correction,mixed);
	}
	// Independent reference kept from Build 97. Test the scoring function
	// at borders, aliasing cache keys and all 81 occupied cells.
	static int UncachedRisk(CCharacter &c, int margin, bool momentum)
	{
		auto *map = c.Collision();
		const auto *k = c.Core();
		const vec2 p = k->m_Pos;
		const int cx = (int)(p.x / 32), cy = (int)(p.y / 32);
		const int radius = std::clamp(1 + margin / 32, 1, 4);
		int risk = 0;
		for(int y = std::max(0, cy-radius); y <= std::min(map->GetHeight()-1, cy+radius); ++y)
		for(int x = std::max(0, cx-radius); x <= std::min(map->GetWidth()-1, cx+radius); ++x)
		{
			const int index = y * map->GetWidth() + x;
			if(!CAvoid::Tile(map->GetTileIndex(index)) && !CAvoid::Tile(map->GetFrontTileIndex(index))) continue;
			const vec2 center(x*32.f+16, y*32.f+16);
			// Project onto the tile square. Tangential motion along an edge
			// should not count as closing speed towards every tile center.
			const vec2 to = center - p;
			const vec2 normal(to.x - std::clamp(to.x, -16.f, 16.f),
				to.y - std::clamp(to.y, -16.f, 16.f));
			const float dist = length(normal);
			const float closing = std::max(0.f, dot(k->m_Vel, normal) / std::max(1.f, dist));
			const float gap = std::max(0.f, dist - 4.f);
			const float accel = std::max(0.1f, (float)k->m_Tuning.m_AirControlAccel);
			const float stop = momentum ? closing*closing/(2*accel) : 0;
			risk = std::max(risk, (int)std::clamp(3*(margin-gap) + std::max(0.f, closing*3 + stop - gap), 0.f, 500.f));
		}
		return risk;
	}
	template<class Bot>
	void VerifyRisk()
	{
		auto *p=w.GetCharacterById(0);
		int checks=0;
		for(int layout=0;layout<3;++layout)
		{
			for(int i=0;i<W*H;++i)
			{
				tiles[i].m_Index=layout==0?TILE_FREEZE:(i%11==0?TILE_DEATH:0);
				front[i].m_Index=layout==2 && (i%7)<2?TILE_LFREEZE:0;
			}
			typename Bot::Context ctx{0};
			for(int step=0;step<256;++step)
			{
				auto core=p->GetCore();
				core.m_Pos=vec2((step*53)%(W*32+80)-40,(step*71)%(H*32+80)-40);
				p->SetCore(core);
				for(int margin:{0,17,32,66,100,150})
				for(int j=0;j<3;++j)
				{
					core.m_Vel=vec2(step%21-10+j*3,step%37-18-j);
					p->SetCore(core);
					const bool momentum=j>0;
					const int expected=UncachedRisk(*p,margin,momentum);
					if constexpr(requires { Bot::Risk(*p,margin,momentum,ctx); })
						Require(Bot::Risk(*p,margin,momentum,ctx)==expected,"cached risk differs from original");
					else
						Require(Bot::Risk(*p,margin,momentum)==expected,"original risk parity");
					++checks;
				}
			}
		}
		std::printf("TACTIC risk n=%d matched=%d\n",checks,checks);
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
		// Learn timing from inputs only, then check an unseen turn and jump.
		auto &profile=bot.m_Profiles[2];
		for(int t=0;t<13;++t)
		{
			auto peer=manual;
			peer.m_Direction=t<7?-1:1;
			target->OnPredictedInput(&peer);
			auto motion=target->GetCore();
			motion.m_TriggeredEvents=(t==2 || t==8)?COREEVENT_GROUND_JUMP:0;
			target->SetCore(motion);
			profile.Update(*target,500+t);
		}
		Require(profile.Likely(512)==CDummyAI::Forecast,"learned movement rhythm");
		bot.React(*target,*self,CDummyAI::Forecast,1);
		Require(target->AvoidInput().m_Direction==-1 && target->AvoidInput().m_Jump,"predicted jump and turn");
		profile.Update(*target,800);
		Require(!profile.turnPeriod && !profile.period,"forget stale motion");
		std::puts("PASS opponent motion forecast and reset");
		bot.m_Allies[0]=true;
		auto *nearby=Spawn(3,705,561,0,0);
		auto *caster=Spawn(4,820,561,0,0);
		Spawn(5,515,561,0,0);
		bot.m_Allies[5]=true;
		action.aim=vec2(-100,0);
		Require(bot.SafeHook(w,*caster,nearby,action,false,false),"clear hook before distant ally");
		bot.m_Allies[3]=true;
		Require(!bot.SafeHook(w,*caster,target,action,false,false),"ally blocks line");
		auto core=caster->GetCore();
		core.m_HookState=HOOK_FLYING;
		core.m_HookDir=vec2(-1,0);
		core.m_HookPos=vec2(740,561);
		caster->SetCore(core);
		Require(!bot.SafeHook(w,*caster,target,action,false,false),"ally blocks in-flight hook");
	}
	// Each test builds its own isolated world. Exercise the same predicted
	// tick twice, as when a snapshot is corrected before the next packet.
	void AuditSlot(int slot)
	{
		hammer=true;
		CDummyAI bot;
		CDummyAI::Squad squad;
		std::array<bool,MAX_CLIENTS> allies{};
		dummy_ai::Roster ids{};
		for(int i=0;i<dummy_ai::Slots;++i)
		{
			ids[i]=i+1;
			allies[i+1]=true;
			Spawn(i+1,420+i*64,561,0,0);
		}
		allies[0]=true;
		const int id=ids[slot],other=(slot+1)%dummy_ai::Slots;
		auto *owner=w.GetCharacterById(0);
		auto *actor=w.GetCharacterById(id);
		owner->m_FreezeTime=120;
		const int mask=1<<slot;
		auto assigned=[&](){return CDummyAI::AssignRescue(w,squad,ids,mask,allies)[slot];};
		Require(assigned()==0,"single eligible rescuer");
		actor->m_FreezeTime=90;
		Require(assigned()<0,"same-tick rescuer frozen");
		actor->m_FreezeTime=0;
		Require(assigned()==0,"same-tick rescuer restored");
		owner->m_FreezeTime=0;
		Require(assigned()<0,"same-tick victim thawed");

		auto previous=manual;
		previous.m_Fire=63;
		previous.m_NextWeapon=7;
		previous.m_PrevWeapon=4;
		auto stop=[&](int mode){
			squad.orders[slot]={id,w.GameTick(),6,dummy_ai::Role::Attack};
			auto output=bot.Step(w,id,0,mode,allies,previous,.016f,nullptr,false,850,true,300,&squad,ids,mask,slot);
			Require(!squad.orders[slot].Current(id,w.GameTick()),"stale order after early return");
			Require(!output.m_Fire && !output.m_Direction && !output.m_Jump && !output.m_Hook &&
				output.m_NextWeapon==7 && output.m_PrevWeapon==4,"neutral release counters");
		};
		bot.m_CommandId=ids[other];bot.m_CommandTick=w.GameTick();
		bot.m_ObserveId=bot.m_LastTarget=6;bot.m_CombatTick=w.GameTick();
		bot.m_LastMode=dummy_ai::Aggressive;bot.m_ObservedKind=1;
		bot.m_Travel.id=ids[other];bot.m_TrailSize=1;
		actor->m_FreezeTime=100;
		stop(dummy_ai::Aggressive);
		Require(bot.m_Learned[6][1]==0.f && bot.m_Travel.id<0 && !bot.m_TrailSize,"identity isolation");
		actor->m_FreezeTime=0;
		stop(dummy_ai::Off);
		Require(bot.m_CommandId<0 && !bot.m_Inputs.count && !bot.m_PeerCount,"disabled controller reset");
		auto *left=Spawn(6,740,561,0,0);
		auto *right=Spawn(7,784,546,0,0);
		auto *second=Spawn(8,780,518,0,0);
		auto &profile=bot.m_Profiles[7];
		profile.tick=500;profile.lastJump=499;profile.hookStart=490;profile.turnPeriod=8;
		profile.Update(*right,509);
		Require(profile.lastJump<0 && !profile.turnPeriod && profile.hookStart<0,"interrupted observations");
		// A single quantized hammer packet can hit both characters.
		// Marking either one friendly must veto exactly the same aim.
		const vec2 aim(44,-30);
		Require(bot.CanSwing(w,*left,*right,aim,false,0) && bot.CanSwing(w,*left,*second,aim,false,0),"dual reach");
		bot.m_Allies[8]=true;
		Require(!bot.CanSwing(w,*left,*right,aim,false,0),"dual strike ally protection");
		bot.m_Allies[8]=false;
		auto before=manual;
		before.m_Fire=62;
		left->OnDirectInput(&before);
		left->OnDirectInput(&before);
		auto swing=manual;
		swing.m_TargetX=44;swing.m_TargetY=-30;
		swing.m_Fire=dummy_ai::Fire(before.m_Fire,true,INPUT_STATE_MASK);
		w.m_AvoidTargetId=6;w.m_AvoidStrikeTarget=7;
		left->OnDirectInput(&swing);
		Require(swing.m_Fire==0 && w.m_AvoidStrikeConnected && length(second->Core()->m_Vel)>0.f,"wrapped double hit");
	}
	void AddSwitchColumn(int x, int type, int delay, bool active)
	{
		map.m_pSwitch = switches;
		map.m_HighestSwitchNumber = 1;
		w.m_Core.InitSwitchers(1);
		w.Switchers()[1].m_aStatus[0] = active;
		for(int y = 1; y < H-1; ++y)
		{
			auto &tile = switches[y*W+x];
			tile.m_Type = type;
			tile.m_Number = 1;
			tile.m_Delay = delay;
		}
	}
	static constexpr int W = 32, H = 22;
	CTile tiles[W*H]{}, front[W*H]{};
	CSpeedupTile speed[W*H]{};
	CTeleTile tele[W*H]{};
	CSwitchTile switches[W*H]{};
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
	bool Mismatch(CAvoid &a,CCharacter &p,int &checked)
	{
		if(!a.m_ExpectedValid)return false;
		++checked;
		return distance(a.m_ExpectedPos,p.Core()->m_Pos)>0.01f || distance(a.m_Expected,p.Core()->m_Vel)>0.01f;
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
	// Run both worlds even for a proven duplicate in this test only.
	int VerifyEquivalentHits()
	{
		using S=CAvoid::Scenario;
		int checked=0;
		CAvoid planner;
		for(int dir:{-1,0,1})
		for(int jump:{0,1})
		for(int hook:{0,1})
		for(int delay:{0,1,4,8})
		{
			CAvoid::Context ctx{0};
			ctx.hammer=1;
			ctx.limit=8;
			ctx.deadline=CAvoid::Clock::time_point::max();
			const CAvoid::Plan plan{{dir,jump,hook,169,363}};
			const int horizon=10+delay;
			CAvoid::Equivalent same;
			const auto ref=planner.Simulate(w,manual,plan,horizon,S::Hit,ctx,0,&same);
			const auto path=planner.m_Work;
			for(auto other:{S::FastHit,S::LateHit,S::RushHit})
			{
				if(!(other==S::FastHit?same.fast:other==S::LateHit?same.late:same.rush))continue;
				const auto v=planner.Simulate(w,manual,plan,horizon,other,ctx);
				Require(v.complete && ref.complete && v.reasons==ref.reasons && v.safe==ref.safe &&
					v.risk==ref.risk && v.uncertain==ref.uncertain && v.settled==ref.settled &&
					path.n==planner.m_Work.n && path.firstVelocity==planner.m_Work.firstVelocity,
					"equivalent hammer outcome");
				for(int j=0;j<path.n;++j)
					Require(path.points[j]==planner.m_Work.points[j] && path.gap[j]==planner.m_Work.gap[j],
						"equivalent hammer trajectory");
				++checked;
			}
		}
		return checked;
	}
	bool Lost()
	{
		auto *p = w.GetCharacterById(0);
		auto k = p->Core();
		return p->m_FreezeTime || k->m_LiveFrozen || k->m_DeepFrozen || k->m_IsInFreeze || p->GameLayerClipped(k->m_Pos);
	}
};
static void CheckSwitchFreezeHorizon()
{
#include "defaults.h"
	constexpr int Horizon = 5;
	g_Config.m_ClAvoid = 1;
	g_Config.m_ClAvoidMode = 4;
	g_Config.m_ClAvoidAutoPrediction = 0;
	g_Config.m_ClAvoidPrediction = Horizon;
	g_Config.m_ClAvoidReactionThreshold = Horizon;
	int checked = 0;
	for(int type : {TILE_FREEZE, TILE_DFREEZE, TILE_LFREEZE})
	for(bool active : {true, false})
	for(int delay : {2, 0})
	{
		AvoidFixture f(16);
		auto *p = f.w.GetCharacterById(0);
		auto core = p->GetCore();
		core.m_Vel.x = 10.f;
		p->SetCore(core);
		f.manual.m_Direction = 1;
		f.AddSwitchColumn(12, type, delay, active);
		const bool freezes = active && (type != TILE_FREEZE || delay > 0);
		CAvoid planner;
		auto out = f.manual;
		planner.Override(f.w, 0, out);
		const auto frozen = [&] {
			return p->m_FreezeTime > 0 || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen;
		};
		for(int t = 0; t <= Horizon; ++t)
		{
			p->OnDirectInput(&f.manual);
			++f.w.m_GameTick;
			p->OnPredictedInput(&f.manual);
			f.w.Tick();
			if(t < Horizon)
				Require(!frozen(), "terminal switch freeze did not trigger early in DDNet replay");
		}
		Require(frozen() == freezes, "terminal switch freeze DDNet replay");
		Require(std::strstr(planner.Status(), freezes ? "hit 5 / 5 ticks" : "hit - / 5 ticks"),
			"terminal switch freeze matches next DDNet tick");
		++checked;
	}
	std::printf("PASS terminal switch freeze parity (%d cases)\n", checked);
#include "defaults.h"
}
static void CheckLegionSwitchContacts()
{
#include "defaults.h"
	int cases=0;
	for(int slot : {0, 1, 2, 3})
	for(int type : {TILE_FREEZE, TILE_DFREEZE, TILE_LFREEZE})
	for(bool active : {false, true})
	for(int delay : {0, 2})
	{
		AvoidFixture f(16);
		if(slot==0)f.w.GetCharacterById(0)->Destroy();
		auto *p=f.Spawn(slot,528,561,0,0);
		p->m_IsLocal=true;
		f.w.m_LocalClientId=slot;
		f.AddSwitchColumn(16,type,delay,active);
		const auto neutral=f.manual;
		p->OnDirectInput(&neutral);
		++f.w.m_GameTick;
		p->OnPredictedInput(&neutral);
		f.w.Tick();
		const bool frozen=p->m_FreezeTime>0 || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen;
		Require(p->Core()->m_IsInFreeze,"Legion switch test exercised tile contact");
		Require(frozen==(active && (type!=TILE_FREEZE || delay>0)),"Legion switch DDNet physical state");
		CDummyAI ai;
		std::array<bool,MAX_CLIENTS> allies{};
		ai.Step(f.w,slot,0,dummy_ai::Aggressive,allies,neutral,0.016f);
		Require((std::strcmp(ai.Status(),"Frozen")==0)==frozen,"Legion avoids interpreting switch contact as active freeze");
		++cases;
	}
	std::printf("PASS Legion switch contact vs actual freeze (%d cases)\n",cases);
}
static void CheckAntiPush()
{
	// Mirror the literal-edge retreat; release or disable the same switch to
	// restore normal control. The older exact edge-stop test remains below.
	for(int sign : {-1,1})
	{
#include "defaults.h"
		g_Config.m_ClAvoid=1;
		g_Config.m_ClAvoidAntiPush=1;
		g_Config.m_ClAvoidMode=4;
		g_Config.m_ClAvoidSimulationBudget=96;
		g_Config.m_ClAvoidBudgetUs=10000;
		AvoidFixture f(16);
		f.Column(sign>0?11:9,TILE_FREEZE);
		auto *p=f.w.GetCharacterById(0);
		auto core=p->GetCore();
		core.m_Pos.x=sign>0?351.f:321.f;
		p->SetCore(core);
		const float start=core.m_Pos.x;
		CAvoid planner;
		auto manual=f.manual;
		manual.m_Direction=sign;
		int opposite=0, towardAfter=0;
		for(int tick=0;tick<16;++tick)
		{
			auto input=manual;
			planner.Override(f.w,0,input);
			if(input.m_Direction==-sign) ++opposite;
			else if(opposite && input.m_Direction==sign) ++towardAfter;
			p->OnDirectInput(&input);
			++f.w.m_GameTick;
			p->OnPredictedInput(&input);
			f.w.Tick();
			Require(!f.Lost(),"anti-push edge survival");
		}
		const float retreat=(start-p->Core()->m_Pos.x)*sign;
		Require(opposite>0 && !towardAfter && retreat>=1.f && retreat<=12.f,
			"anti-push bounded mirrored retreat without oscillation");
		manual.m_Direction=-sign;
		Require(!planner.Override(f.w,0,manual),"anti-push manual direction restored");
		g_Config.m_ClAvoidAntiPush=0;
		manual.m_Direction=0;
		Require(!planner.Override(f.w,0,manual),"anti-push disabled");
		// With the switch off, an ordinary freeze edge still uses the original
		// protection. Check the original exact gap independently.
		AvoidFixture legacyEdge(30);
		CAvoid legacyPlanner;
		for(int tick=0;tick<legacyEdge.duration;++tick)
		{
			auto in=legacyEdge.manual;
			auto *tee=legacyEdge.w.GetCharacterById(0);
			legacyPlanner.Override(legacyEdge.w,0,in);
			tee->OnDirectInput(&in);
			++legacyEdge.w.m_GameTick;
			tee->OnPredictedInput(&in);
			legacyEdge.w.Tick();
			Require(!legacyEdge.Lost(),"anti-push off preserves original protection");
		}
		Require(legacyEdge.w.GetCharacterById(0)->Core()->m_Pos.x==321.f,"anti-push off original exact gap");
		std::printf("PASS anti-push edge sign=%d retreat=%.1f reverse=%d\n",sign,retreat,opposite);
	}
#include "defaults.h"
}
static void CheckJumpHook()
{
#include "defaults.h"
	g_Config.m_ClAvoid=1;
	int hazards=0, safe=0, forced=0;
	for(int dx : {-1,0,1})
	for(int dy : {-1,0,1})
	{
		if(!dx && !dy) continue;
		for(int layout=0;layout<8;++layout)
		for(int held : {0,1})
		{
			AvoidFixture f(16);
			f.Row(7,TILE_SOLID);
			const int side=dx ? dx : held ? 1 : -1;
			if(layout==1) f.Row(14,TILE_FREEZE);
			if(layout==2) f.Row(15,TILE_FREEZE);
			if(layout==3)
			{
				f.Row(16,TILE_FREEZE);
				f.Column(10+side,TILE_FREEZE);
			}
			if(layout==4)
			{
				f.Column(9,TILE_SOLID);
				f.Column(11,TILE_SOLID);
				f.Row(14,TILE_FREEZE);
			}
			if(layout>=5)
				for(int x=1;x<AvoidFixture::W-1;++x)
					f.front[14*AvoidFixture::W+x].m_Index=TILE_FREEZE;
			auto *p=f.w.GetCharacterById(0);
			if(layout==6)
			{
				auto core=p->GetCore();
				core.m_HookState=HOOK_GRABBED;
				core.m_HookPos=vec2(336+side*64,256);
				p->SetCore(core);
			}
			CAvoid planner;
			bool unavoidable=false;
			for(int t=0;t<36;++t)
			{
				auto input=f.manual;
				input.m_TargetX=dx*300;
				input.m_TargetY=dy*300;
				input.m_Direction=layout==3 ? side : 0;
				input.m_Jump=held || !t;
				input.m_Hook=1;
				if(((layout==5 || layout==7) && t==1) || (layout==5 && t==7))
					p->AddVelocity(vec2(side*3,-4));
				if(layout==5 && t==1 && !p->IsGrounded() && (p->Core()->m_Jumped&1))
				{
					// The first impulse was not observable at takeoff. Bound
					// the best possible braking in this empty, full-width shaft:
					// even grant a fresh jump every tick after releasing, a
					// vertical floor hook and favorable position rounding.
					const auto &tune=p->Core()->m_Tuning;
					float y=p->GetPos().y, vy=p->Core()->m_Vel.y;
					for(int step=1;step<=12 && vy<0.f;++step)
					{
						if(step==7) vy-=4.f;
						vy+=tune.m_Gravity;
						if(step>1) vy=std::max(vy,-(float)tune.m_AirJumpImpulse);
						vy+=0.3f*tune.m_HookDragAccel+0.01f;
						y+=std::ceil(vy);
						if(y<15*32-1) unavoidable=true;
					}
				}
				const bool changed=planner.Override(f.w,0,input);
				if(!layout)
				{
					Require(!changed && input.m_Jump==(held || !t) && input.m_Hook &&
						input.m_TargetX==dx*300 && input.m_TargetY==dy*300 && !input.m_Direction,
						"safe jump and hook changed");
					++safe;
				}
				p->OnDirectInput(&input);
				++f.w.m_GameTick;
				p->OnPredictedInput(&input);
				f.w.Tick();
				if(f.Lost() && unavoidable && t>=7)
				{
					++forced;
					break;
				}
				if(f.Lost())
					std::fprintf(stderr,"jump-hook aim=%d,%d layout=%d held=%d tick=%d %s\n",dx,dy,layout,held,t,planner.Status());
				Require(!f.Lost(),"jump and hook trajectory");
			}
			if(layout && !f.Lost()) ++hazards;
		}
	}
	std::printf("PASS jump-hook survived=%d forced-after-push=%d unchanged=%d\n",hazards,forced,safe);
#include "defaults.h"
}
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
	Require(hammer.Apply(f.w,0,in,true) && in.m_Fire == 2, "hammer immediate fire");
	Require(!hammer.Apply(f.w,0,in,true) && in.m_Fire == 2, "no repeat same tick");
	hammer.Reset();
	Require(in.m_Fire == 2, "hammer reset preserves counter");
	g_Config.m_ClAvoidIgnoreFrozen = 1;
	frozen->m_FreezeTime = 0;
	Require(hammer.Apply(f.w,0,in,true) && in.m_Fire == 4, "unfrozen target after reset");
	// The centered swing would hit both characters. The user's existing
	// diagonal aim can hit the intended target while leaving the frozen tee alone.
	AvoidFixture angled(16);
	auto *self = angled.w.GetCharacterById(0);
	self->SetActiveWeapon(WEAPON_HAMMER);
	self->SetWeaponGot(WEAPON_HAMMER,true);
	self->SetWeaponAmmo(WEAPON_HAMMER,10);
	angled.w.m_AvoidTargetId = 1;
	angled.Spawn(1,393,561,0,0);
	auto *protectedTee = angled.Spawn(2,378,526,0,0);
	protectedTee->m_FreezeTime = 100;
	const auto protectedVelocity = protectedTee->Core()->m_Vel;
	CAutoHammer safeHammer;
	auto diagonal = angled.manual;
	diagonal.m_TargetX = 400;
	diagonal.m_TargetY = 220;
	self->OnDirectInput(&diagonal);
	Require(safeHammer.Apply(angled.w,0,diagonal,true) && diagonal.m_Fire == 2 &&
		diagonal.m_TargetX == 400 && diagonal.m_TargetY == 220, "preserve safe manual hammer angle");
	self->OnDirectInput(&diagonal);
	Require(angled.w.m_AvoidHammerHit && protectedTee->m_FreezeTime == 100 &&
		protectedTee->Core()->m_Vel == protectedVelocity, "hammer hits target without touching frozen tee");

	std::puts("PASS hammer world selection, strict overlap, safe manual angle and reset");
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
	// Two tracks produce the same wire angle. The nearer frozen tee is
	// still a valid manual target even when the farther tee has the lower ID.
	AvoidFixture aligned(16);
	auto *self = aligned.w.GetCharacterById(0);
	aligned.Spawn(1,496,441,0,0);
	aligned.Spawn(2,416,501,0,0)->m_FreezeTime=100;
	g_Config.m_ClAvoidHookAimFov=100;
	g_Config.m_ClAvoidHookAimPredict=0;
	aim.Reset();
	in=aligned.manual;
	in.m_Hook=1;
	Require(aim.Apply(aligned.w,0,in,true,true) && in.m_TargetX==800 && in.m_TargetY==-600,
		"coincident hook rays keep every eligible target");
	self->OnDirectInput(&in);
	++aligned.w.m_GameTick;
	self->OnPredictedInput(&in);
	aligned.w.Tick();
	Require(self->Core()->HookedPlayer()==2,"first contact with nearer frozen tee");
	g_Config.m_ClAvoidHookAimPredict=1;
	g_Config.m_ClAvoidHookAimFov=5;
	std::puts("PASS hook aim moving target, FOV, coincident rays and manual-only activation");
}

// These are real input replays. A corrected angle or a fire pulse alone isn't a hit.
static void CheckManualAllies()
{
	const int oldFov=g_Config.m_ClAvoidHookAimFov;
	g_Config.m_ClAvoidHookAimFov=100;
	int hooked=0,hammered=0;
	for(int i=0;i<48;++i)
	{
		const int id=i%4==3?15:1+i%4;
		std::array<bool,MAX_CLIENTS> allies{};
		allies[id]=id<4 || dummy_ai::AllowedName("friend, helper","helper");
		{
			AvoidFixture f(16);
			auto *p=f.w.GetCharacterById(0);
			f.Spawn(id,480+4*i,497-(i%3)*10,(i%7)-3,-i%6);
			auto in=f.manual;
			in.m_Hook=1;
			CHookAim aim;
			Require(CDummyAI::Select(f.w,0,0,dummy_ai::Aggressive,allies,800)==-1,"ally as Legion enemy");
			Require(aim.Apply(f.w,0,in,true,true),"manual ally correction");
			for(int t=0;t<7;++t)
			{
				p->OnDirectInput(&in);
				++f.w.m_GameTick;
				p->OnPredictedInput(&in);
				f.w.Tick();
				if(p->Core()->HookedPlayer()==id){++hooked;break;}
			}
		}
		{
			AvoidFixture f(16);
			auto *p=f.w.GetCharacterById(0);
			p->SetActiveWeapon(WEAPON_HAMMER);
			p->SetWeaponGot(WEAPON_HAMMER,true);
			p->SetWeaponAmmo(WEAPON_HAMMER,10);
			f.w.m_AvoidTargetId=id;
			f.Spawn(id,336+(i%2?1:-1)*(34+i%28),561,0,0);
			CAutoHammer hammer;
			auto in=f.manual;
			p->OnDirectInput(&in);
			p->OnPredictedInput(&in);
			Require(!hammer.Apply(f.w,0,in,false),"manual weapon conflict");
			Require(hammer.Apply(f.w,0,in,true),"manual ally hammer");
			p->OnDirectInput(&in);
			++f.w.m_GameTick;
			p->OnPredictedInput(&in);
			f.w.Tick();
			hammered+=f.w.m_AvoidHammerHit;
			Require(!hammer.Apply(f.w,0,in,true),"reload conflict");
		}
	}
	{
		AvoidFixture f(16);
		f.Column(13,TILE_SOLID);
		f.Spawn(1,556,491,0,0);
		auto in=f.manual;
		in.m_Hook=1;
		CHookAim aim;
		Require(!aim.Apply(f.w,0,in,true,true) && !in.m_TargetY,"no correction through solid");
	}
	g_Config.m_ClAvoidHookAimFov=oldFov;
	std::printf("ASSIST ally hook=%d/48 hammer=%d/48 Legion excluded=48/48\n",hooked,hammered);
	Require(hooked>=46 && hammered==48,"manual ally contacts");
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

// Freeze is between the bot and target. Count actual attachments, releases,
// and uninterrupted freeze after release separately from contact.
static void PullBench()
{
	int grabs=0,releases=0,stable=0,unsafe=0,idle=0;
	for(int trial=0;trial<40;++trial)
	{
		AvoidFixture f(16);
		f.hammer=true;
		const int side=trial%2?1:-1;
		auto *self=f.Spawn(1,592-side*58,561,0,0);
		auto *target=f.Spawn(2,592+side*(42+trial/2*4),561,0,0);
		auto *layer=trial%4<2?f.tiles:f.front;
		for(int y=1;y<18;++y)layer[y*AvoidFixture::W+18].m_Index=TILE_FREEZE;
		f.w.m_AvoidTargetId=2;
		f.w.m_LocalClientId=1;
		self->m_IsLocal=true;
		CDummyAI bot;
		std::array<bool,MAX_CLIENTS> allies{};
		CNetObj_PlayerInput input{};
		bool grabbed=false,released=false;
		int streak=0,idleTicks=0;
		for(int tick=0;tick<260;++tick)
		{
			input=bot.Step(f.w,1,0,dummy_ai::Aggressive,allies,input,0.016f);
			if(tick<20 && !grabbed && !input.m_Hook && !input.m_Direction && !input.m_Jump)++idleTicks;
			if(self->Core()->HookedPlayer()==2 && !input.m_Hook)released=true;
			self->OnDirectInput(&input);
			++f.w.m_GameTick;
			self->OnPredictedInput(&input);
			f.w.Tick();
			if(self->m_FreezeTime)break;
			grabbed|=self->Core()->HookedPlayer()==2;
			const bool inside=layer[f.map.GetPureMapIndex(target->GetPos())].m_Index==TILE_FREEZE;
			streak=released && inside && target->m_FreezeTime>0 && self->Core()->HookedPlayer()!=2?streak+1:0;
			if(streak==180 || (tick>=79 && !streak))break;
		}
		grabs+=grabbed;
		releases+=released;
		stable+=streak==180 && !self->m_FreezeTime;
		unsafe+=self->m_FreezeTime!=0;
		idle+=idleTicks==20;
	}
	std::printf("BOT pull trials=40 grabs=%d releases=%d persistent180=%d unsafe=%d idle20=%d\n",grabs,releases,stable,unsafe,idle);
	Require(grabs>0 && releases>0 && stable>0 && !unsafe && !idle,"hook pull across freeze");
}

static void TimerBench()
{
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
		// At ground friction 0.5, 6 units/tick of initial speed need not
		// take a tee out of a whole tile. Exercise both cases, and require
		// actual DDNet ticks to confirm the direction of the prediction.
		const int left=x/32*32;
		for(bool leaves : {false,true})
		{
			CGameWorld replay;
			replay.CopyWorldAvoid(&f.w);
			replay.m_LocalClientId=1;
			const float origin=leaves?(side>0?left+2.f:left+30.f):left+16.f;
			for(int id : {1,2})
			{
				auto *p=replay.GetCharacterById(id);
				auto core=p->GetCore();
				core.m_Pos.x+=origin-x;
				if(id==2)core.m_Vel=vec2(-side*6.f,0.f);
				p->SetCore(core);
				p->m_Pos=core.m_Pos;
			}
			const int selected=CDummyAI::Select(replay,1,0,dummy_ai::Aggressive,allies,800);
			for(int tick=0;tick<8;++tick)
			{
				++replay.m_GameTick;
				replay.Tick();
			}
			const auto position=replay.GetCharacterById(2)->GetPos();
			Require((layer[f.map.GetPureMapIndex(position)].m_Index!=TILE_FREEZE)==leaves,
				"passive DDNet replay confirms sliding fixture");
			Require(selected==(leaves?2:-1),leaves?"sliding off strip must remain a target":"sliding to a stop on strip is not a target");
		}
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
			const int idx=f.map.GetPureMapIndex(target->GetPos());
			streak=target->m_FreezeTime>0 && layer[idx].m_Index==TILE_FREEZE?streak+1:0;
		}
		active+=acted;
		unsafe+=self->m_FreezeTime!=0;
		returned+=streak>=5 && !self->m_FreezeTime;
		bool stays=streak>=5 && !self->m_FreezeTime;
		CNetObj_PlayerInput idle{};
		idle.m_PlayerFlags=PLAYERFLAG_PLAYING;
		idle.m_TargetY=-1;
		idle.m_Fire=input.m_Fire;
		for(int tick=0;stays && tick<180;++tick)
		{
			self->OnDirectInput(&idle);
			++f.w.m_GameTick;
			self->OnPredictedInput(&idle);
			f.w.Tick();
			stays=target->m_FreezeTime>0 && layer[f.map.GetPureMapIndex(target->GetPos())].m_Index==TILE_FREEZE;
		}
		persistent+=stays;
	}
	std::printf("BOT timer active=%d/80 stable=%d/80 unsafe=%d\n",active,returned,unsafe);
	std::printf("BOT timer persistent180=%d/80\n",persistent);
	Require(active>=70 && returned>=60 && persistent>=50 && !unsafe,"timer return regression");
}

// Keep simulating after control stops. A countdown outside the layer,
// including a high-speed crossing, is not a lasting freeze.
static bool RemainsFrozen(AvoidFixture &f,CCharacter &self,CCharacter &target,CNetObj_PlayerInput input)
{
	input.m_Direction=input.m_Hook=input.m_Jump=0;
	input.m_Fire=dummy_ai::Fire(input.m_Fire,false,INPUT_STATE_MASK);
	for(int tick=0;tick<=180;++tick)
	{
		const int i=f.map.GetPureMapIndex(target.GetPos());
		if(self.m_FreezeTime || target.m_FreezeTime<=0 ||
			(f.map.GetTileIndex(i)!=TILE_FREEZE && f.map.GetFrontTileIndex(i)!=TILE_FREEZE))return false;
		if(tick==180)break;
		self.OnDirectInput(&input);
		++f.w.m_GameTick;
		self.OnPredictedInput(&input);
		f.w.Tick();
	}
	return true;
}

template<class Bot> static void MovingBench(const char *version,bool mirrored=false)
{
	for(int style=0;style<6;++style)
	{
		int frozen=0,inside=0,unsafe=0,stable=0,touched=0,latency=0,stalls=0;
		for(int trial=0;trial<40;++trial)
		{
			AvoidFixture f(16);
			f.hammer=true;
			auto *self=f.Spawn(1,mirrored?912:480,561,0,0);
			auto *target=f.Spawn(2,mirrored?864-trial*4:520+trial*4,561,0,0);
			f.Column(mirrored?20:22,TILE_FREEZE);
			if(mirrored)f.Row(12,TILE_SOLID);
			f.w.m_AvoidTargetId=2;
			f.w.m_LocalClientId=1;
			self->m_IsLocal=true;
			Bot bot;
			std::array<bool,MAX_CLIENTS> allies{};
			CNetObj_PlayerInput input{};
			int first=-1,idle=0,longest=0;
			for(int tick=0;tick<60;++tick)
			{
				const auto before=input;
				input=bot.Step(f.w,1,0,dummy_ai::Aggressive,allies,input,0.016f);
				auto opponent=f.manual;
				opponent.m_Direction=style>=4?0:(style==0 && (tick/10)%2?1:-1);
				opponent.m_Jump=(style==1 || style==4) && tick%16==3;
				opponent.m_Hook=(style==2 || style==5) && tick%18<14;
				if(mirrored)opponent.m_Direction*=-1;
				opponent.m_TargetX=mirrored?280:-280;
				opponent.m_TargetY=-240;
				self->OnDirectInput(&input);
				target->OnDirectInput(&opponent);
				++f.w.m_GameTick;
				self->OnPredictedInput(&input);
				target->OnPredictedInput(&opponent);
				f.w.Tick();
				if(first<0 && (self->Core()->HookedPlayer()==2 || f.w.m_AvoidHammerHit))first=tick+1;
				if(!target->m_FreezeTime && !self->m_FreezeTime && !input.m_Direction && !input.m_Hook &&
					!input.m_Jump && input.m_Fire==before.m_Fire && length(self->Core()->m_Vel)<0.25f)++idle;
				else idle=0;
				longest=std::max(longest,idle);
				if(self->m_FreezeTime)break;
			}
			unsafe+=self->m_FreezeTime!=0;
			if(first>=0){++touched;latency+=first;}
			stalls+=longest>=15;
			if(!self->m_FreezeTime && target->m_FreezeTime>0)
			{
				++frozen;
				stable+=RemainsFrozen(f,*self,*target,input);
				inside+=f.map.GetTileIndex(f.map.GetPureMapIndex(target->GetPos()))==TILE_FREEZE;
			}
		}
		std::printf("BOT moving %s style=%d frozen=%d/40 inside=%d unsafe=%d stable180=%d contact=%d first=%.2f idle15=%d\n",version,style,frozen,inside,unsafe,stable,touched,touched?float(latency)/touched:0.f,stalls);
	}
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
		std::printf("COST %s %s n=%zu mean_us=%.2f p95=%.2f p99=%.2f max=%.2f\n",version,name,n,sum/n,samples[(n*95-1)/100],samples[(n*99-1)/100],samples.back());
		samples.clear();
	};
	for(int mode:{dummy_ai::Guardian,dummy_ai::Aggressive})
	{
		int early=0,wins=0,unsafe=0,contacts=0,hits=0,crossed=0,stable=0;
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
			wins+=!self->m_FreezeTime && (rescue?target->m_FreezeTime==0:target->m_FreezeTime>0);
			if(!rescue)stable+=RemainsFrozen(f,*self,*target,input);
		}
		report(mode==dummy_ai::Aggressive?"attack":"rescue");
		if(mode==dummy_ai::Aggressive)std::printf("BOT aggressive24=%d/400 stable180=%d/400\n",early,stable);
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

static void CheckReplayIsolation()
{
	AvoidFixture f(16);
	f.hammer=true;
	f.Spawn(1,580,561,0,0);
	f.Spawn(2,630,561,0,0);
	CGameWorld sim;
	for(int pass=0;pass<8;++pass)
	{
		if(pass==3)f.Spawn(9,744,561,0,0);
		sim.CopyWorldAvoid(&f.w);
		auto *a=sim.GetCharacterById(1);
		auto *b=sim.GetCharacterById(2);
		Require(a && b && a!=f.w.GetCharacterById(1) && b!=f.w.GetCharacterById(2),"independent trial");
		Require(!sim.m_AvoidStrikeConnected && sim.m_AvoidStrikeTarget==-1,"clear last trial contact");
		sim.m_AvoidTargetId=1;
		sim.m_AvoidStrikeTarget=2;
		auto in=f.manual;
		a->OnDirectInput(&in);
		in.m_Fire=2;
		in.m_TargetX=pass%2?-200:200;
		a->OnDirectInput(&in);
		Require(sim.m_AvoidStrikeConnected==(pass%2==0),"a pulse alone is not contact");
		Require(f.w.GetCharacterById(2)->Core()->m_Vel==vec2(0,0) && !f.w.m_pChild,"isolated force");
	}
	std::array<bool,MAX_CLIENTS> allies{};
	CDummyAI bot;
	auto in=f.manual;
	in.m_NextWeapon=62;in.m_PrevWeapon=4;
	auto out=bot.Step(f.w,1,0,dummy_ai::Aggressive,allies,in,0.016f);
	Require(out.m_NextWeapon==62 && out.m_PrevWeapon==4,"preserve weapon counters");
	std::puts("PASS detached world reuse, roster change, real hammer contacts, weapon counters");
}

static void CheckSquad()
{
	using namespace dummy_ai;
	using Clock=std::chrono::steady_clock;
	const Roster ids{0,1,2,3};
	std::array<bool,MAX_CLIENTS> allies{};
	for(int id:ids)allies[id]=true;
	const auto init=[](CCharacter &p){
		p.m_IsLocal=true;
		p.SetActiveWeapon(WEAPON_HAMMER);
		p.SetWeaponGot(WEAPON_HAMMER,true);
		p.SetWeaponAmmo(WEAPON_HAMMER,10);
	};
	int rescues=0;
	for(int cycle=0;cycle<16;++cycle)
	{
		AvoidFixture f(16);
		f.hammer=true;
		f.Spawn(1,378+cycle,561,0,0);
		f.Spawn(2,764,561,0,0);
		f.Spawn(3,722-cycle,561,0,0);
		for(int id:ids)init(*f.w.GetCharacterById(id));
		f.w.GetCharacterById(0)->m_FreezeTime=120;
		f.w.GetCharacterById(2)->m_FreezeTime=120;
		CDummyAI::Squad team;
		auto jobs=CDummyAI::AssignRescue(f.w,team,ids,15,allies);
		Require(jobs==Roster{-1,0,-1,2},"two separate rescue lanes");
		jobs=CDummyAI::AssignRescue(f.w,team,ids,2,allies);
		Require(jobs==Roster{-1,0,-1,-1},"disabled rescuer");
		CAiBudget budget;
		std::array<CDummyAI,4> bots;
		std::array<CNetObj_PlayerInput,4> inputs{};
		for(int tick=0;tick<18;++tick)
		{
			for(int k=0;k<4;++k)
			{
				const int s=(k+cycle)%4;
				inputs[s]=bots[s].Step(f.w,s,0,Hybrid,allies,inputs[s],0.016f,&budget,false,Share(0.016f,4),true,0,&team,ids,15,s);
			}
			for(int s:ids)f.w.GetCharacterById(s)->OnDirectInput(&inputs[s]);
			++f.w.m_GameTick;
			for(int s:ids)f.w.GetCharacterById(s)->OnPredictedInput(&inputs[s]);
			f.w.Tick();
			if(!f.w.GetCharacterById(0)->m_FreezeTime && !f.w.GetCharacterById(2)->m_FreezeTime)
			{
				++rescues;
				break;
			}
		}
	}
	std::printf("SQUAD simultaneous rescues=%d/16\n",rescues);
	Require(rescues==16,"free both before timers expire");
	for(float frame:{0.008f,0.016f,0.025f})
	{
		AvoidFixture f(16);
		f.hammer=true;
		for(int s=1;s<4;++s)f.Spawn(s,336+s*152,561,0,0);
		for(int s:ids)
		{
			init(*f.w.GetCharacterById(s));
			f.Spawn(4+s,392+s*152,561,0,0);
		}
		CDummyAI::Squad team;
		CAiBudget budget;
		std::array<CDummyAI,4> bots;
		std::array<CNetObj_PlayerInput,4> inputs{};
		int acted[4]{},bad=0,over=0;
		std::vector<int> times;
		for(int tick=0;tick<100;++tick)
		{
			const auto start=Clock::now();
			for(int k=0;k<4;++k)
			{
				const int s=(k+tick)%4;
				const auto before=inputs[s];
				auto out=bots[s].Step(f.w,s,0,Aggressive,allies,before,frame,&budget,false,Share(frame,4),true,0,&team,ids,15,s);
				acted[s]+=out.m_Direction || out.m_Hook || out.m_Jump || out.m_Fire!=before.m_Fire;
				Require(!(out.m_Fire&1) && (out.m_PlayerFlags&PLAYERFLAG_PLAYING),"per-slot counters");
				inputs[s]=out;
			}
			const int elapsed=(int)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
			times.push_back(elapsed);
			over+=elapsed>Share(frame,1)+100;
			for(int s:ids)f.w.GetCharacterById(s)->OnDirectInput(&inputs[s]);
			++f.w.m_GameTick;
			for(int s:ids)f.w.GetCharacterById(s)->OnPredictedInput(&inputs[s]);
			f.w.Tick();
			for(int s:ids)
			{
				const int held=f.w.GetCharacterById(s)->Core()->HookedPlayer();
				bad+=held>=0 && held<4;
			}
		}
		std::sort(times.begin(),times.end());
		std::printf("SQUAD frame_ms=%.0f active=%d,%d,%d,%d allyHooks=%d p95_us=%d p99_us=%d max_us=%d over100us=%d/100\n",
			frame*1000,acted[0],acted[1],acted[2],acted[3],bad,times[94],times[98],times.back(),over);
		for(int n:acted)Require(n>0,"no starved slot");
		Require(!bad,"four-AI friendly hook");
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

// Fixed inputs and geometry. Count only rescues before the natural thaw.
static void CombatPressure()
{
#include "defaults.h"
	const char *names[]={"shove","hammer","hook","cross","pit","duel"};
	for(int scenario=0;scenario<6;++scenario)
	{
		int lost=0,contact=0,hits=0,won=0,taken=0;
		for(int trial=0;trial<24;++trial)
		{
			AvoidFixture f(16);
			f.hammer=true;
			const int side=trial%2?1:-1;
			const int x=640+side*(32+4*(trial/2));
			const bool across=scenario>=2 && scenario<=4;
			const int y=scenario==0?460:561;
			auto *self=f.Spawn(1,x,y,0,0);
			auto *target=f.Spawn(2,across?640-side*64:x+side*(40+trial/2*2),y,0,0);
			f.Column(13,TILE_SOLID);
			f.Column(27,TILE_SOLID);
			if(scenario==4)
			{
				for(int col=19;col<=20;++col)
				{
					f.tiles[18*f.W+col].m_Index=0;
					f.tiles[19*f.W+col].m_Index=TILE_FREEZE;
				}
			}
			else f.Column(side==1?19:20,TILE_FREEZE);
			if(scenario==5)f.Column(side==1?25:14,TILE_FREEZE);
			f.w.m_AvoidTargetId=f.w.m_LocalClientId=1;
			f.w.m_AvoidStrikeTarget=2;
			self->m_IsLocal=true;
			CDummyAI ai;
			std::array<bool,MAX_CLIENTS> allies{};
			allies[0]=true;
			CNetObj_PlayerInput input{},enemy=f.manual;
			bool touched=false;
			for(int tick=0;tick<75;++tick)
			{
				if(!scenario && tick==2)self->AddVelocity(vec2(-side*(16+trial/2%4),-2));
				input=ai.Step(f.w,1,0,dummy_ai::Aggressive,allies,input,0.016f);
				const auto aim=self->GetPos()-target->GetPos();
				enemy.m_TargetX=int(aim.x*10);
				enemy.m_TargetY=int(aim.y*10);
				enemy.m_Hook=(scenario==2 || scenario==5) && tick%22<17;
				if(scenario==1 || scenario==5)
				{
					enemy.m_Direction=aim.x>0?1:-1;
					if(tick%8==2)enemy.m_Fire=(enemy.m_Fire+2)&INPUT_STATE_MASK;
				}
				f.w.m_AvoidStrikeConnected=f.w.m_AvoidHammerHit=false;
				self->OnDirectInput(&input);
				target->OnDirectInput(&enemy);
				++f.w.m_GameTick;
				self->OnPredictedInput(&input);
				target->OnPredictedInput(&enemy);
				f.w.Tick();
				hits+=f.w.m_AvoidStrikeConnected;
				taken+=f.w.m_AvoidHammerHit;
				touched|=self->Core()->HookedPlayer()==2 || f.w.m_AvoidStrikeConnected;
				if(std::getenv("TRACE_DUEL") && trial==std::atoi(std::getenv("TRACE_DUEL")))
					std::printf("D%d %d x%.0f y%.0f v%.1f dir%d j%d hook%d hit%d enemy%.0f %s\n",scenario,tick,self->GetPos().x,self->GetPos().y,self->Core()->m_Vel.x,input.m_Direction,input.m_Jump,input.m_Hook,f.w.m_AvoidStrikeConnected,target->GetPos().x,ai.Status());
				if(self->m_FreezeTime)break;
			}
			lost+=self->m_FreezeTime>0;
			contact+=touched;
			won+=!self->m_FreezeTime && target->m_FreezeTime>0;
		}
		std::printf("PRESSURE %s n=24 freeze=%d contact=%d hits=%d taken=%d win=%d\n",names[scenario],lost,contact,hits,taken,won);
	}
}

static void RescuePaths()
{
#include "defaults.h"
	const char *names[]={"motion","push","wall","floor","sealed","direct","pit","coast","shove","descent"};
	for(int scenario=0;scenario<10;++scenario)
	{
		int freezes=0,saved=0,total=0,stuck=0,blockedInputs=0;
		for(int trial=0;trial<12;++trial)
		{
			AvoidFixture f(16);
			f.hammer=true;
			auto *ally=f.w.GetCharacterById(0);
			const bool rescue=scenario>=2 && scenario<=5;
			const int x=scenario>=7?544+trial*4:580+trial*5;
			auto *bot=f.Spawn(1,x,scenario<2 || scenario>=7?460:scenario==3?433:561,scenario==0?-12-trial%4:scenario==7?-14:0,scenario==9?10:0);
			bot->m_IsLocal=true;
			f.w.m_LocalClientId=1;
			if(rescue)ally->m_FreezeTime=145;
			if(scenario<2 || scenario==7 || scenario==8)
			{
				f.Column(15,TILE_FREEZE);
				f.Column(22,TILE_SOLID);
			}
			if(scenario==2 || scenario==4)
				for(int y=scenario==4?1:16-trial%3;y<18;++y)f.tiles[y*f.W+14].m_Index=TILE_SOLID;
			if(scenario==3)
			{
				// Stand over the ally. The opening on the right requires first moving away.
				for(int col=1;col<=21;++col)f.tiles[14*f.W+col].m_Index=TILE_SOLID;
			}
			if(scenario==9)
			{
				f.Row(16,TILE_FREEZE);f.Row(10,TILE_SOLID);
				auto core=bot->GetCore();core.m_Jumped=2;core.m_JumpedTotal=1;bot->SetCore(core);
			}
			if(scenario==6)
			{
				for(int col=12;col<17;++col)
				{
					f.tiles[18*f.W+col].m_Index=0;
					f.tiles[19*f.W+col].m_Index=TILE_FREEZE;
				}
			}
			CDummyAI ai;
			std::array<bool,MAX_CLIENTS> allies{};
			allies[0]=true;
			CNetObj_PlayerInput input{};
			int idle=0;
			bool jam=false;
			vec2 anchor=bot->GetPos();
			for(int tick=1;tick<=120;++tick)
			{
				if((scenario==1 || scenario==8) && tick==3)bot->AddVelocity(vec2(-16-trial%4,-2));
				input=ai.Step(f.w,1,0,dummy_ai::Guardian,allies,input,0.016f,nullptr,true,850,true,100);
				const bool wall=f.map.IntersectLine(bot->GetPos(),ally->GetPos(),nullptr,nullptr)!=0;
				if(wall && input.m_Hook && bot->Core()->m_HookState==HOOK_IDLE)++blockedInputs;
				bot->OnDirectInput(&input);
				++f.w.m_GameTick;
				bot->OnPredictedInput(&input);
				f.w.Tick();
				if(bot->m_FreezeTime){++freezes;break;}
				if(rescue && !ally->m_FreezeTime){++saved;total+=tick;break;}
				if(distance(anchor,bot->GetPos())>12.f){anchor=bot->GetPos();idle=0;}
				else if(wall && (input.m_Direction || input.m_Hook || input.m_Jump))++idle;
				jam|=idle>=20;
				if(std::getenv("PATH_TRACE") && trial==0 && tick%5==1)
					std::printf("%s %d %.0f %.0f dir=%d j=%d h=%d %s\n",names[scenario],tick,bot->GetPos().x,bot->GetPos().y,input.m_Direction,input.m_Jump,input.m_Hook,ai.Status());
			}
			stuck+=jam;
		}
		std::printf("PATH %s n=12 freeze=%d saved=%d sumTicks=%d stuck=%d launchesBlockedLOS=%d\n",names[scenario],freezes,saved,total,stuck,blockedInputs);
	}
}

#include "legion.inc"
#include "tactics.inc"
#include "validation.inc"
#include "awareness.inc"
#include "stability.inc"
#include "aggressive.inc"
#include "legion5.inc"

// Scripted inputs use only the public controller APIs. A trajectory
// crossing a freeze center is a loss even on the last deferred movement.
static void VerticalLab()
{
#include "defaults.h"
	g_Config.m_ClAvoid=1;
	std::printf("VERT memory avoid=%zu hold=%zu bot=%zu\n",sizeof(CAvoid),sizeof(CAirHold),sizeof(CDummyAI));
	const char *names[]={"rise","fall","swing","balance","hold","pinch","stackBalance","stackHold"};
	for(int scenario=0;scenario<8;++scenario)
	{
		const int mode=scenario<6?scenario:scenario-3;
		int lost=0,close=0,active=0,errors=0,near=0,checked=0,miss=0,stable=0;
		const int runs=24;
		for(int j=0;j<runs;++j)
		{
			AvoidFixture f(16);
			const int side=j%2?1:-1;
			const bool up=mode==0 || mode==2;
			const int row=up?10:mode==3?17:15;
			const int boundary=32*(row+int(up));
			f.Row(6,TILE_SOLID);
			for(int i=1;i<f.W-1;++i)
				(j%4<2?f.front:f.tiles)[row*f.W+i].m_Index=TILE_FREEZE;
			delete f.w.GetCharacterById(0);
			const int start=up?boundary+132+j*3:mode==3?532:mode==4?boundary-2-j%12:boundary-110-j*3;
			auto *p=f.Spawn(0,496,start,0,0);
			auto k=p->GetCore();
			k.m_Vel=vec2(mode==2?side*(2+j%5):0,mode==1?2+j%6:0);
			if(up){k.m_HookState=HOOK_GRABBED;k.m_HookPos=vec2(496+(mode==2?side*88:0),224);}
			p->SetCore(k);p->m_Pos=k.m_Pos;
			if(mode==3)
			{
				auto *base=f.Spawn(1,496+side*(j%9),561,0,0);
				base->m_FreezeTime=180;
			}
			if(mode==5)
			{
				f.Column(15+side*4,TILE_FREEZE);
				for(int other=1;other<=2;++other)
				{
					auto *peer=f.Spawn(other,496+side*(other==1?170:-158),start-(other-1)*32,0,0,true);
					auto grab=f.manual;
					grab.m_Hook=1;
					peer->OnDirectInput(&grab);peer->OnPredictedInput(&grab);
				}
			}
			f.w.m_AvoidTargetId=0;
			CAvoid planner;CAirHold hold;CAiBudget shared;
			int gap=1000;
			bool failed=false,engaged=false;
			for(int t=0;t<42;++t)
			{
				auto in=f.manual;
				if(up){in.m_Hook=1;in.m_TargetX=mode==2?side*88:0;in.m_TargetY=-300;}
				if(mode==3 && t==10)p->AddVelocity(vec2(side*(1+j%3),0));
				if(mode==5 && t==7)p->AddVelocity(vec2(side*(4+j%5),-2));
				if(mode==5 && t==12)
				{
					auto release=f.manual;
					auto *peer=f.w.GetCharacterById(j%2+1);
					peer->OnDirectInput(&release);peer->OnPredictedInput(&release);
				}
				const auto before=in;
				auto *budget=scenario>=6?&shared:nullptr;
				bool assist=mode==3?hold.Balance(f.w,0,in,true,budget,0.016f):
					mode==4?hold.Apply(f.w,0,in,true,true,0,budget,0.016f):planner.Override(f.w,0,in,j%3);
				// Replay the same order used by the manual connection. Both
				// controllers draw time from the same ledger on each tick.
				if(budget)assist|=planner.Override(f.w,0,in,j%3,0.016f,false,budget);
				engaged|=assist;
				errors+=in.m_Fire!=before.m_Fire || in.m_WantedWeapon!=before.m_WantedWeapon;
				p->OnDirectInput(&in);++f.w.m_GameTick;
				p->OnPredictedInput(&in);f.w.Tick();
				if(budget || (mode!=3 && mode!=4))miss+=f.Mismatch(planner,*p,checked);
				const int d=int(up?p->GetPos().y-boundary:boundary-p->GetPos().y);
				gap=std::min(gap,d);
				const int at=f.map.GetPureMapIndex(p->GetPos());
				if(f.Lost() || f.map.GetTileIndex(at)==TILE_FREEZE || f.map.GetFrontTileIndex(at)==TILE_FREEZE)
				{failed=true;break;}
			}
			lost+=failed;active+=engaged;
			if(!failed)
			{
				close+=gap<=8;
				near+=std::max(0,gap);
				stable+=std::abs(p->GetPos().y-start)<=16.f;
			}
		}
		std::printf("VERT %s n=%d lost=%d close8=%d gapSum=%d stable=%d active=%d errors=%d mismatch=%d checked=%d\n",
			names[scenario],runs,lost,close,near,stable,active,errors,miss,checked);
		Require(!errors,"vertical recovery changed weapon or fire");
	}
}

// Additional local worlds. Keep the withheld delay and target actions
// out of the planner. Rotate the actor and mirror each family of maps.
static void AdverseLab()
{
#include "defaults.h"
#include "profile.h"
	g_Config.m_SvFreezeDelay=3;
	g_Config.m_SvTeam=0;
	const unsigned pass=std::getenv("PASS")?std::max(1,std::atoi(std::getenv("PASS"))):1;
	const char *names[]={"roofJump","roofAnchor","reversal","queue5","jitter","twoAttackers","guardianWall","guardianPressure"};
	for(int mode=0;mode<8;mode++)
	{
		unsigned seed=0x971acdfu+mode*0x14235u+(pass-1)*129973u;
		int survived=0,won=0,held=0,contacts=0,count=0;
		double elapsed=0;
		auto sample=[&](unsigned n){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return int(seed%n);};
		for(int j=0;j<80;j++)
		{
			const bool rescue=mode>=6;
			int side=(j/4+j%4)%2?1:-1,id=1+j%4;
			int col=14+sample(4),cx=col*32+16;
			int x=cx-side*(206+sample(55)),gap=55+sample(120);
			const int roof=11+sample(3),period=12+sample(12),phase=sample(8),bias=sample(50);
			AvoidFixture f(16);
			f.hammer=true;
			auto *owner=f.w.GetCharacterById(0);
			auto core=owner->GetCore();
			core.m_Pos=vec2(rescue?cx+side*(76+sample(53)):cx-side*386,561);
			owner->SetCore(core);owner->m_Pos=core.m_Pos;
			++f.w.m_GameTick;
			f.w.Tick();
			if(rescue)
			{
				owner->m_FreezeTime=190;
				for(int row=16-sample(3);row<18;row++) f.tiles[row*f.W+col].m_Index=TILE_SOLID;
				f.Row(6+sample(2),TILE_SOLID);
			}
			else
			{
				f.Column(col,TILE_FREEZE);
				f.Row(mode<2?roof:5+sample(6),TILE_SOLID);
			}
			auto *p=f.Spawn(id,x,561,side*(sample(7)-3),0);
			auto *q=rescue?owner:f.Spawn(6,x+side*gap,561,side*(sample(7)-3),0);
			auto *r=(mode==5 || mode==7)?f.Spawn(7,x-side*(67+sample(37)),561,side*2,0):nullptr;
			f.w.m_AvoidTargetId=f.w.m_LocalClientId=id;
			f.w.m_AvoidStrikeTarget=q->GetCid();
			p->m_IsLocal=true;
			CDummyAI ai;
			std::array<bool,MAX_CLIENTS> allies{};allies[0]=true;
			auto in=f.manual,opp=f.manual,flank=f.manual;
			std::array<CNetObj_PlayerInput,160> history{};
			int safe=1,success=0,steady=0,hooked=0,stable=0,steps=0;
			double us=0;
			for(int t=0;t<(rescue?140:78);t++)
			{
				auto begin=std::chrono::steady_clock::now();
				in=ai.Step(f.w,id,0,rescue?dummy_ai::Guardian:dummy_ai::Aggressive,allies,in,.016f,nullptr,false,mode>=5?850:1500);
				us+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();++steps;
				history[t]=in;
				// Switch between three and five ticks. Each change may
				// replay or skip a packet without reversing the stream.
				const int delay=mode==3?5:mode==4?3+std::min(2,std::min((t%32)/4,(31-t%32)/4)):0;
				auto sent=t<delay?f.manual:history[t-delay];
				auto attack=[&](CCharacter *who,CNetObj_PlayerInput &cmd,int skew){
					const auto d=p->GetPos()-who->GetPos();
					cmd.m_TargetX=int(10*d.x);cmd.m_TargetY=int(10*d.y);
					cmd.m_Direction=d.x>0?1:-1;
					cmd.m_Hook=(t+skew)%period<period-4;
					if(length(d)<63 && (t+skew)%4==0)cmd.m_Fire=(cmd.m_Fire+2)&INPUT_STATE_MASK;
					who->OnDirectInput(&cmd);
				};
				if(r)attack(r,flank,phase+6);
				if(mode==5)attack(q,opp,phase);
				else if(!rescue)
				{
					opp.m_Direction=(mode==2 && (t+phase)%(period*2)>=period)?side:-side;
					opp.m_Jump=mode==0 && (t+phase)%period==0;
					opp.m_Hook=mode==1 && (t+phase)%period<period-4;
					opp.m_TargetX=-side*(240+bias);opp.m_TargetY=-210-bias;
					q->OnDirectInput(&opp);
				}
				p->OnDirectInput(&sent);++f.w.m_GameTick;
				p->OnPredictedInput(&sent);
				if(!rescue)q->OnPredictedInput(&opp);
				if(r)r->OnPredictedInput(&flank);
				f.w.Tick();
				hooked|=p->Core()->HookedPlayer()==q->GetCid();
				if(p->m_FreezeTime || p->GameLayerClipped(p->GetPos())){safe=0;break;}
				if(rescue)
				{
					steady=q->m_FreezeTime?0:steady+1;
					if(steady>=15){success=1;break;}
				}
			}
			if(!rescue && safe)
			{
				success=(q->m_FreezeTime>0 || (r && r->m_FreezeTime>0));
				if(success && !r)stable=RemainsFrozen(f,*p,*q,in);
			}
			survived+=safe;won+=success;held+=stable;contacts+=hooked;
			elapsed+=us;count+=steps;
		}
		std::printf("ADVERSE %s n=80 safe=%d won=%d held180=%d hook=%d mean_us=%.2f\n",
			names[mode],survived,won,held,contacts,elapsed/count);
	}
}

// Mirrored, isolated combat worlds. A timer hit is not a capture.
// After the time limit let the opponent keep trying to escape with no
// further help from the attacker, including after the normal thaw time.
static void ResistanceLab()
{
#include "defaults.h"
#include "profile.h"
	g_Config.m_SvFreezeDelay=3;
	g_Config.m_SvTeam=0;
	const unsigned pass=std::getenv("PASS")?std::max(1,std::atoi(std::getenv("PASS"))):1;
	const char *names[]={"retreat","duelist","counterHook","sidestep","wide","shallow","breakout","boxed"};
	for(int mode=0;mode<8;++mode)
	{
		unsigned rng=0x61360bdu+mode*26908u+pass*69491u;
		auto draw=[&](unsigned n){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return int(rng%n);};
		int safe=0,win=0,secured=0,hooks=0,miss=0,swings=0,hits=0,inside=0,spared=0,steps=0,pulled=0;
		const int runs=32;
		for(int trial=0;trial<runs;++trial)
		{
			const int side=(trial+trial/4)%2?-1:1,id=1+trial%4;
			const int col=14+draw(4),center=col*32+16;
			const int width=mode==4?2:1,roof=7+draw(6);
			const int period=14+draw(11),phase=draw(9);
			const bool across=mode==0 || (mode>=4 && mode<=6);
			const int start=across?-90-draw(94):62+draw(79);
			const int goal=across?58+draw(93):start+49+draw(93);
			const int vx=draw(5)-2,enemyVx=draw(5)-2;
			AvoidFixture f(16);
			f.hammer=true;
			auto *owner=f.w.GetCharacterById(0);
			auto core=owner->GetCore();
			core.m_Pos=vec2(center-side*395,561);
			owner->SetCore(core);owner->m_Pos=core.m_Pos;
			++f.w.m_GameTick;
			f.w.Tick();
			// Leave the floor intact even under a one-tile column.
			f.Row(roof,TILE_SOLID);
			for(int i=0;i<width;++i)
			{
				if(mode==5)f.front[17*f.W+col].m_Index=TILE_FREEZE;
				else for(int y=roof+1;y<18;++y)f.tiles[y*f.W+col-side*i].m_Index=TILE_FREEZE;
			}
			if(mode==7)
				for(int y=roof+1;y<18;++y)f.tiles[y*f.W+col+side*10].m_Index=TILE_FREEZE;
			auto *p=f.Spawn(id,center+side*start,561,side*vx,0);
			auto *q=f.Spawn(6,center+side*goal,561,side*enemyVx,0);
			f.w.m_AvoidTargetId=f.w.m_LocalClientId=id;
			f.w.m_AvoidStrikeTarget=6;
			p->m_IsLocal=true;
			CDummyAI ai;
			std::array<bool,MAX_CLIENTS> allies{};
			allies[0]=true;
			auto cmd=f.manual,enemy=f.manual;
			bool lost=false,won=false,stay=true,shot=false,attached=false,arrived=false,towed=false;
			for(int t=0;t<300;++t)
			{
				const auto d=p->GetPos()-q->GetPos();
				const auto before=cmd;
				if(t<120)
				{
					cmd=ai.Step(f.w,id,0,dummy_ai::Aggressive,allies,cmd,.016f);
					++steps;
					if(cmd.m_Hook && !before.m_Hook){++hooks;shot=true;attached=false;}
					if(!cmd.m_Hook && shot){miss+=!attached;shot=false;}
					if(cmd.m_Fire!=before.m_Fire && !(before.m_Fire&1))++swings;
					if(!cmd.m_Hook && cmd.m_Fire==before.m_Fire && q->m_FreezeTime>0)++spared;
				}
				else
				{
					cmd.m_Direction=cmd.m_Jump=cmd.m_Hook=0;
					cmd.m_Fire=dummy_ai::Fire(cmd.m_Fire,false,INPUT_STATE_MASK);
				}
				const int toward=d.x>0?1:-1;
				enemy.m_Direction=across?side:toward;
				if(mode==3)enemy.m_Direction=(t+phase)%(period*2)<period?toward:-toward;
				// Between two banks, brake ahead of the nearer strip.
				// The defender may also stop short and punish a jump.
				const float offset=side*(q->GetPos().x-center);
				const bool boxed=mode==7;
				const int away=boxed?(offset>160.f?-side:side):(q->GetPos().x>center?1:-1);
				if(boxed)
				{
					if(offset<55.f || offset>265.f)enemy.m_Direction=away;
					else if((t+phase)%period<4)enemy.m_Direction=0;
				}
				if(t>=120)enemy.m_Direction=away;
				const bool escape=mode==3 || mode==4 || (boxed && length(d)<84.f) || (mode==6 && p->Core()->HookedPlayer()==6) || t>=120;
				enemy.m_Jump=escape && (t+phase)%period==0;
				enemy.m_Hook=(mode==2 || boxed || escape) && (t+phase)%period<period-4;
				enemy.m_TargetX=across || t>=120?enemy.m_Direction*270:int(d.x*10);
				enemy.m_TargetY=across || t>=120?-230:int(d.y*10);
				if(length(d)<63.f && (t+phase)%3==0)enemy.m_Fire=(enemy.m_Fire+2)&INPUT_STATE_MASK;
				q->OnDirectInput(&enemy);
				f.w.m_AvoidStrikeConnected=false;
				p->OnDirectInput(&cmd);
				if(t<120)hits+=f.w.m_AvoidStrikeConnected;
				++f.w.m_GameTick;
				p->OnPredictedInput(&cmd);
				q->OnPredictedInput(&enemy);
				f.w.Tick();
				attached|=p->Core()->m_HookState==HOOK_GRABBED;
				const int cell=f.map.GetPureMapIndex(q->GetPos());
				const bool on=q->m_FreezeTime>0 && (f.map.GetTileIndex(cell)==TILE_FREEZE || f.map.GetFrontTileIndex(cell)==TILE_FREEZE);
				if(!arrived && t<120 && p->Core()->HookedPlayer()==6)towed=true;
				arrived|=on;
				if(p->m_FreezeTime || p->GameLayerClipped(p->GetPos())){if(t<120)lost=true;stay=false;break;}
				if(t==119)won=q->m_FreezeTime>0;
				if(t>=119 && !on){stay=false;break;}
			}
			if(shot)miss+=!attached;
			safe+=!lost;win+=won;secured+=won && stay;inside+=arrived;pulled+=won && stay && towed;
		}
		std::printf("RESIST %s n=%d safe=%d frozen=%d held180=%d entered=%d casts=%d missed=%d swings=%d hits=%d quiet=%d steps=%d pulled=%d\n",
			names[mode],runs,safe,win,secured,inside,hooks,miss,swings,hits,spared,steps,pulled);
	}
}

int AvoidBench()
{
	const char *names[] = {"fall","speed","corridor","surrounded","jumps","ceiling","pull","multi","hammer","push","death","speedup","teleport","tuning","lead10","drop3","long","manual","deep","live","parallel","release","edgePull","edgeWalk","heldCeiling","drag150","releaseDrag","hitEarly","hitLate","hitStagger","edgeLeft","aimJitter","gap8","gap12","releaseInput","coastRight","coastLeft","pullRelease","returnHome","cancelReturn","returnOff","splitPull","splitStrong","reversePair","sameTick","spread","latePair","pullHit","pushLeft","pinch","noHazard","mirrorPair","mirrorEarly","mirrorLate","mirrorStagger","slot","slotLeft","slotRight","swingRight","swingLeft","between","safeHook","fastRight","fastLeft"};
	g_Config.m_SvFreezeDelay = 3;
	g_Config.m_SvTeam = 0;
	// Standalone replays also produce scores if a different suite fails.
	// Keep the full benchmark below intact, including all safety gates.
	if(std::getenv("LEGION_RESIST")){ResistanceLab();return 0;}
	if(std::getenv("LEGION_ADVERSE")){AdverseLab();return 0;}
	if(std::getenv("LEGION_AUDIT"))
	{
#include "defaults.h"
#include "profile.h"
		for(int i=0;i<dummy_ai::Slots;++i)AvoidFixture(16).AuditSlot(i);
		std::puts("AUDIT PASS 4 slots, reassignment, packet ownership, identity, cadence, hammer wrap and ally protection");
		return 0;
	}
	if(std::getenv("LEGION_PROFILE"))
	{
#include "defaults.h"
#include "profile.h"
		MovingBench<CDummyAI>("obsidian");
		MovingBench<CDummyAI>("obsidian-low",true);
		return 0;
	}
	if(std::getenv("AVOID_VERTICAL_TEST")){VerticalLab();return 0;}
	if(std::getenv("LEGION_EDGE_ONLY")){PressureRecovery();return 0;}
	if(std::getenv("LEGION_PARITY")){MotionParity();return 0;}
	if(std::getenv("LEGION_LAB5"))
	{
#include "defaults.h"
		AvoidFixture(16).Evidence<CAvoid>();
		Legion5Lab<CAirHold>();
		Legion5Lab<CAirHold>(true);
		ReacquireLab();
		return 0;
	}
	if(std::getenv("LEGION_CORE"))
	{
#include "defaults.h"
		g_Config.m_ClAvoidDummyAdaptive=1;
		BotBench<CDummyAI,CAirHold>("current");
		MovingBench<CDummyAI>("current");
		MovingBench<CDummyAI>("mirror-low",true);
		return 0;
	}
	if(const char *scenario=std::getenv("AGG4"))
	{
		AggressiveLab(std::atoi(scenario),std::getenv("TRIALS")?std::atoi(std::getenv("TRIALS")):1000,std::getenv("MULTI")!=nullptr);
		return 0;
	}
	if(std::getenv("STABILITY")) { StabilityLab(); return 0; }
	if(std::getenv("AVOID_AWARE_TEST")) { AwarenessLab(); return 0; }
	if(std::getenv("AVOID_VALIDATION_TEST")) { ValidationLab(); return 0; }
	if(std::getenv("AVOID_TACTICS_TEST")) { TacticsLab(); return 0; }
	if(std::getenv("AVOID_LEGION_TEST")) { LegionLab(); return 0; }
	if(std::getenv("AVOID_RESCUE_TEST"))
	{
		RescuePaths();
		CombatPressure();
		CheckSquad();
		CheckLegionSwitchContacts();
		return 0;
	}
	CheckSwitchFreezeHorizon();
	CheckAntiPush();
	CheckJumpHook();
	CheckControls();
	CheckHammer();
	CheckHookAim();
	CheckManualAllies();
	CheckDummyAI();
	AvoidFixture(16).VerifyInput();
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
			if(s == 30 && variant == 2) Require(!lost && f.w.GetCharacterById(0)->Core()->m_Pos.x >= 321 && f.w.GetCharacterById(0)->Core()->m_Pos.x <= 333, "left gap with bounded anti-push retreat");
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
			std::printf("PERF %d %s n=%zu mean_us=%.2f p95=%.2f p99=%.2f max=%.2f\n", variant, times == &idle ? "safe" : "cases", times->size(),
				total/times->size(), (*times)[(times->size()*95-1)/100], (*times)[(times->size()*99-1)/100],times->back());
		}
		if(variant == 2) Require(saves == 54 && threats == 54 && !lostWins && !regressions && !falseActions, "54/54 safety and zero regression gate");
	}
	g_Config.m_ClAvoidDummyAdaptive=1;
	BotBench<CDummyAI47,CAirHold47>("47");
	BotBench<CDummyAI75,CAirHold>("75");
	BotBench<CDummyAI,CAirHold>("current");
	TimerBench();
	PullBench();
	MovingBench<CDummyAI47>("47");
	MovingBench<CDummyAI75>("75");
	MovingBench<CDummyAI>("current");
	MovingBench<CDummyAI>("mirror-low",true);
	CheckReplayIsolation();
	CheckSquad();
	CheckSharedBudget();
	return 0;
}
