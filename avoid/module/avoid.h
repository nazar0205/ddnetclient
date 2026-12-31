#pragma once
#include "avoid_search.h"
#include "ai_budget.h"

#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>
#include <game/mapitems.h>

#include <bitset>
#include <chrono>
#include <cstdio>
#if defined(__linux__)
#include <sys/resource.h>
#endif

class CAvoid
{
	using Clock = std::chrono::steady_clock;
	using Action = avoid::Action;
	using Result = avoid::Outcome;
	using Plan = avoid::Candidate;
	enum : unsigned
	{
		Freeze = 1, Death = 2, Deep = 4, Live = 8, Pull = 16, Push = 32,
		Hammer = 64, Speedup = 128, Fall = 256, Fly = 512, Multi = 1024
	};
	enum class Scenario { Hold, Release, Reverse, Split, Hit, SecondHit, Combo, Approach, LateRelease, FastHit, LateHit, SplitOther, DragTurn, CrossHit, RushHit, Squeeze };
	struct Path
	{
		std::array<vec2, 51> points{};
		std::bitset<51> gap{};
		int n = 0;
		vec2 tip{}, firstVelocity{}, firstPosition{};
		bool hook = false;
	};
	// Static game/front tiles only. One cache per Override, shared by
	// all candidates. Dynamic switch activation remains in Simulate.
	struct Neighborhood
	{
		int x=0, y=0, radius=0, count=0;
		std::array<unsigned char,81> offsets{};
	};
	struct Context
	{
		int id, nearCount = 0, pulls = 0, hammer = -1, secondHammer = -1;
		bool impact = false;
		Clock::time_point deadline{};
		int runs = 0, limit = 0, previews = 0, tails = 0;
		std::array<Neighborhood,16> nearby{};
		struct Probe
		{
			vec2 pos{},vel{};
			int margin=-1,risk=0;
			bool momentum=false;
			float accel=0.f;
		};
		std::array<Probe,32> probes{};
	};
	CGameWorld m_Sim;
	Path m_Base{}, m_Selected{}, m_Work{}, m_Worst{};
	bool m_Danger = false, m_Verified = false, m_Drawing = false;
	float m_HoldX = 0;
	bool m_Holding = false;
	int m_ImpactUntil = -1;
	int m_EdgePushDir = 0, m_ImpulseDir = 0;
	float m_EdgePushStart = 0.f;
	bool m_ExpectedValid = false, m_SteeringOnly = false;
	vec2 m_ExpectedPos{};
	int m_PullTicks = 0, m_ReturnUntil = -1;
	float m_HomeY = 0;
	int m_LastId = -1, m_LastTick = -1;
	Action m_Manual{};
	Plan m_Plan{};
	bool m_HavePlan = false;
	vec2 m_Expected{};
	std::array<float, 128> m_Times{};
	int m_Size = 0, m_Cursor = 0;
	float m_Avg = 0, m_P95 = 0, m_P99 = 0;
	long m_Peak = 0;
	char m_Status[192] = "Avoid | Idle", m_Perf[192]{};

	static Action Read(const CNetObj_PlayerInput &in)
	{
		return {in.m_Direction, in.m_Jump, in.m_Hook, in.m_TargetX, in.m_TargetY};
	}
	static void Write(CNetObj_PlayerInput &in, Action a)
	{
		in.m_Direction = a.dir;
		in.m_Jump = a.jump;
		in.m_Hook = a.hook;
		in.m_TargetX = a.x;
		in.m_TargetY = a.y;
	}
	static unsigned Tile(int tile)
	{
		switch(tile)
		{
		case TILE_FREEZE: return Freeze;
		case TILE_DFREEZE: return Deep;
		case TILE_LFREEZE: return Live;
		case TILE_DEATH: return Death;
		default: return 0;
		}
	}
	static unsigned Hazard(CCharacter &c)
	{
		const auto *k = c.Core();
		const vec2 pos = k->m_Pos;
		if(c.GameLayerClipped(pos)) return Death;
		if(k->m_Invincible || k->m_Super) return 0;
		const float r = c.GetProximityRadius() / 3.f;
		auto *map = c.Collision();
		for(float x : {-r, r}) for(float y : {-r, r})
			if(map->GetCollisionAt(pos.x+x, pos.y+y) == TILE_DEATH ||
				map->GetFrontCollisionAt(pos.x+x, pos.y+y) == TILE_DEATH) return Death;
		if(k->m_DeepFrozen) return Deep;
		if(k->m_LiveFrozen) return Live;
		if(c.m_FreezeTime > 0) return Freeze;
		return 0;
	}
	static bool Enabled(unsigned reason)
	{
		// Physical hazards and possible causes are independent. Switches for
		// individual counters control the extra responses, never the sensor.
		return ((reason & Death) && g_Config.m_ClAvoidAntiDeath) ||
			((reason & Deep) && g_Config.m_ClAvoidAntiDeepFreeze) ||
			((reason & Live) && g_Config.m_ClAvoidAntiLiveFreeze) ||
			((reason & Freeze) && g_Config.m_ClAvoidAntiFreeze);
	}
	static const char *Reason(unsigned r)
	{
		if(r & Death) return "death";
		if(r & Deep) return "deep freeze";
		if(r & Live) return "live freeze";
		if(r & Hammer) return "hammer?";
		if(r & Multi) return "multi pull";
		if(r & Pull) return "pull";
		if(r & Push) return "contact";
		if(r & Speedup) return "speedup";
		if(r & Fall) return "fall";
		if(r & Fly) return "flight";
		return r ? "freeze" : "-";
	}
	// Local clearance is only a ranking signal. Never override solely on proximity.
	static int Risk(CCharacter &c, int margin, bool momentum, Context &ctx)
	{
		auto *map = c.Collision();
		const auto *k = c.Core();
		const vec2 p = k->m_Pos;
		const int cx = (int)(p.x / 32), cy = (int)(p.y / 32);
		const int radius = std::clamp(1 + margin / 32, 1, 4);
		// Exact per-decision memoization. Only static geometry contributes
		// to Risk. Switches, contacts and actual physics still run every tick.
		const unsigned hash=unsigned(int(p.x))+13u*unsigned(int(p.y))+7u*unsigned(int(k->m_Vel.x*8));
		auto &probe=ctx.probes[hash%ctx.probes.size()];
		if(probe.margin==margin && probe.momentum==momentum && probe.pos==p && probe.vel==k->m_Vel &&
			probe.accel==float(k->m_Tuning.m_AirControlAccel))
			return probe.risk;
		const unsigned key=unsigned(cx)+5u*unsigned(cy)+7u*unsigned(radius);
		auto &area=ctx.nearby[key%ctx.nearby.size()];
		if(area.radius!=radius || area.x!=cx || area.y!=cy)
		{
			area.x=cx;
			area.y=cy;
			area.radius=radius;
			area.count=0;
			for(int y = std::max(0, cy-radius); y <= std::min(map->GetHeight()-1, cy+radius); ++y)
			for(int x = std::max(0, cx-radius); x <= std::min(map->GetWidth()-1, cx+radius); ++x)
			{
				const int index = y * map->GetWidth() + x;
				if(Tile(map->GetTileIndex(index)) || Tile(map->GetFrontTileIndex(index)))
					area.offsets[area.count++]=static_cast<unsigned char>((y-cy+4)*9+x-cx+4);
			}
		}
		int risk = 0;
		for(int i=0;i<area.count;++i)
		{
			const int x=cx+area.offsets[i]%9-4;
			const int y=cy+area.offsets[i]/9-4;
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
		probe={p,k->m_Vel,margin,risk,momentum,float(k->m_Tuning.m_AirControlAccel)};
		return risk;
	}
	static void Anchors(CCharacter &c, avoid::Options &o, Clock::time_point deadline, unsigned cause)
	{
		if(!o.aim || !o.hook) return;
		const auto *k = c.Core();
		const float reach = std::clamp((float)k->m_Tuning.m_HookLength, 0.f, 1600.f);
		const float speed = std::max(1.f, (float)k->m_Tuning.m_HookFireSpeed);
		const vec2 pos = k->m_Pos;
		const bool lift = o.strike || (cause & Hammer) || k->m_Vel.y < -4.f;
		const float bias = std::atan2(-k->m_Vel.x, lift ? -std::max(4.f, -k->m_Vel.y) : std::max(4.f, k->m_Vel.y));
		const float launch = CCharacterCore::PhysicalSize() * 1.5f;
		if(reach <= launch) return;
		std::array<float, 32> scores{}, angles{};
		std::array<float, 8> sectorAngle{}, sectorScore{};
		sectorScore.fill(1e9f);
		const int limit = std::clamp(g_Config.m_ClAvoidHookCandidates, 2, 32);
		const int accuracy = std::clamp(g_Config.m_ClAvoidHookAccuracy, 8, 96);
		const int rays = o.smart ? (o.urgentHook || o.dragging ? accuracy : std::max(8, accuracy * (o.mode == 0 ? 10 : o.mode == 2 ? 36 : 20)/48)) : 4;
		const float step = 6.2831853f / rays;
		auto test = [&](float angle) {
			if(Clock::now() >= deadline) return;
			const vec2 dir(std::sin(angle), -std::cos(angle));
			vec2 hit;
			int tele = 0;
			const int tile = c.Collision()->IntersectLineTeleHook(pos + dir*launch, pos + dir*reach, &hit, nullptr, &tele);
			if(tile != TILE_SOLID && tile != TILE_TELEINHOOK) return;
			const float dist = distance(hit, pos);
			if(dist < 1.f || dist > reach) return;
			const float flight = std::ceil(std::max(0.f, dist-launch) / speed);
			if(flight > o.horizon) return;
			float score = -12.f * (g_Config.m_ClAvoidCounterHook ? o.counter : 0) * dir.x + flight * 2 + dir.y * (lift ? -14.f : 6.f) + dot(dir, k->m_Vel) * 0.6f + (tele ? 4 : 0);
			const int sector = (int)std::lround(angle * (8.f/6.2831853f)) & 7;
			if(score < sectorScore[sector]) { sectorAngle[sector] = angle; sectorScore[sector] = score; }
			for(int i = 0; i < o.count; ++i)
				if(std::cos(angle - angles[i]) > 0.993f)
				{
					if(score >= scores[i]) return;
					for(int j = i; j+1 < o.count; ++j)
					{
						scores[j] = scores[j+1];
						angles[j] = angles[j+1];
					}
					--o.count;
					break;
				}
			int j = o.count;
			while(j && score < scores[j-1])
			{
				if(j < limit) { scores[j] = scores[j-1]; angles[j] = angles[j-1]; }
				--j;
			}
			if(j >= limit) return;
			scores[j] = score;
			angles[j] = angle;
			o.count = std::min(o.count + 1, limit);
		};
		for(int i = 0; i < rays; ++i) test(i*step);
		if(o.smart)
		{
			test(bias);
			if(g_Config.m_ClAvoidCounterHook && o.counter) test(o.counter * 1.57079633f);
			if(o.strike) test(3.14159265f);
			const auto coarse = angles;
			const int n = std::min(o.count, 3);
			for(int i = 0; i < n; ++i)
				for(float offset : {-0.45f, 0.45f}) test(coarse[i] + offset*step);
			if((o.emergency || o.dragging || o.mode == 2) && o.count)
			{
				const float best = angles[0];
				for(float offset : {-0.2f, 0.2f, -0.08f, 0.08f}) test(best + offset*step);
			}
		}
		// Keep top choices and include distinct surfaces in the early beam.
		if(o.smart && !o.combo && !o.hold && o.count && limit > 2)
		{
			int slot = std::min(2, o.count);
			for(int sector : {0, 4, 2, 6, 1, 7, 3, 5})
			{
				if(slot >= limit || sectorScore[sector] >= 1e9f) continue;
				const float a = sectorAngle[sector];
				bool covered = false;
				for(int j=0; j<slot; ++j) covered |= std::cos(a-angles[j]) > 0.97f;
				if(covered) continue;
				int j=slot;
				while(j<o.count && std::cos(a-angles[j])<0.993f) ++j;
				if(j<o.count) std::swap(angles[j],angles[slot]);
				else { angles[slot]=a; o.count=std::max(o.count,slot+1); }
				++slot;
			}
		}
		for(int i = 0; i < o.count; ++i)
			o.anchors[i] = {0, 0, 1, (int)std::lround(400*std::sin(angles[i])), (int)std::lround(-400*std::cos(angles[i]))};
	}
	// Record whether changing a requested hammer delay or rush would
	// change any actual peer input during this particular replay.
	struct Equivalent
	{
		bool fast=true,late=true,rush=true;
	};
	static void PeerInputs(CGameWorld &w, CCharacter &local, Scenario scenario, int t, int hammer, int second = -1, Equivalent *same = nullptr)
	{
		const bool striking = scenario == Scenario::Hit || scenario == Scenario::Combo ||
			scenario == Scenario::FastHit || scenario == Scenario::LateHit ||
			scenario == Scenario::CrossHit || scenario == Scenario::RushHit;
		const bool dropping = scenario == Scenario::LateRelease && t == 4;
		const bool turning = scenario == Scenario::DragTurn && t == 3;
		if(t > 0 && !striking && !dropping && !turning) return;
		CGameWorld::CEntityIterator it(&w, CGameWorld::ENTTYPE_CHARACTER);
		int active = 0;
		while(auto *p = static_cast<CCharacter *>(it.Next()))
		{
			if(p == &local || !p->CanCollide(local.GetCid())) continue;
			const vec2 offset = local.Core()->m_Pos - p->Core()->m_Pos;
			const bool pair = scenario == Scenario::Combo || scenario == Scenario::CrossHit;
			const bool delayed = pair && p->GetCid() == second;
			const bool attacker = striking && (p->GetCid() == hammer || delayed);
			const bool pulling = p->Core()->HookedPlayer() == local.GetCid();
			auto in = p->AvoidInput();
			// A predicted release is already in the input, even while the
			// core still reports an attachment from the previous tick.
			// Keep the observed command in the nominal replay. Other
			// scenarios deliberately explore continued and opposing pulls.
			if(pulling && scenario==Scenario::Hold && !in.m_Hook)continue;
			if(pulling && (t == 0 || dropping || turning))
			{
				const bool split = scenario == Scenario::Split || scenario == Scenario::SplitOther;
				const bool letGo = split && (active++ % 2 == (scenario == Scenario::Split ? 0 : 1));
				in.m_Hook = !dropping && scenario != Scenario::Release && !letGo;
				if(turning) in.m_Direction = offset.x < 0 ? 1 : -1;
				if(scenario == Scenario::Reverse || scenario == Scenario::Split)
					in.m_Direction = in.m_Direction ? -in.m_Direction : (offset.x < 0 ? 1 : -1);
			}
			else if(scenario == Scenario::Squeeze && length(offset) < 112.f)
				in.m_Direction = offset.x + 3.f*(local.Core()->m_Vel.x-p->Core()->m_Vel.x) > 0 ? 1 : -1;
			else if(scenario == Scenario::Approach && length(offset) < 112.f)
				in.m_Direction = offset.x > 0 ? 1 : -1;
			else if(!attacker) continue;
			if(attacker && p->GetActiveWeapon() == WEAPON_HAMMER)
			{
				in.m_TargetX = (int)offset.x;
				in.m_TargetY = (int)offset.y;
				const int fire = p->AvoidFire();
				// Only request a swing when the simulated character is ready and in
				// reach. The original FireWeapon decides contact, force and cooldown.
				const float radius = p->GetProximityRadius();
				const float reach = radius*0.75f + radius*0.5f + local.GetProximityRadius();
				const int gap = std::clamp((int)(length(offset)/14.f), 2, 5);
				const int delay = scenario == Scenario::CrossHit ? (delayed ? 0 : gap) :
					delayed ? 1+gap : scenario == Scenario::FastHit ? 0 : scenario == Scenario::LateHit ? 4 : 1;
				if(scenario == Scenario::RushHit && length(offset) > radius*1.5f)
					in.m_Direction = offset.x > 0 ? 1 : -1;
				const bool press = avoid::ReadyToStrike(t, delay, p->AvoidReload(), fire & 1, length(offset), reach);
				if(same)
				{
					if(t==0 && avoid::ReadyToStrike(0,0,p->AvoidReload(),fire & 1,length(offset),reach))
						same->fast=false;
					if(t<4 && press)same->late=false;
					if(length(offset)>radius*1.5f && in.m_Direction!=(offset.x>0?1:-1))
						same->rush=false;
				}
				in.m_Fire = (fire + ((fire & 1) != (int)press)) & INPUT_STATE_MASK;
				p->OnDirectInput(&in);
			}
			p->OnPredictedInput(&in);
		}
	}
	Result Simulate(CGameWorld &source, const CNetObj_PlayerInput &input, const Plan &plan,
		int horizon, Scenario scenario, Context &ctx, int futureTicks = 0, Equivalent *same = nullptr)
	{
		m_Work.n = 0;
		m_Work.hook = false;
		if(ctx.runs >= ctx.limit || Clock::now() >= ctx.deadline) return {};
		++ctx.runs;
		m_Sim.CopyWorldAvoid(&source);
		m_Sim.m_LocalClientId = m_Sim.m_AvoidTargetId = ctx.id;
		auto &cfg = m_Sim.m_WorldConfig;
		cfg.m_PredictEvents = false;
		cfg.m_PredictDDRace = cfg.m_PredictTiles = true;
		cfg.m_PredictFreeze = 1;
		if(scenario == Scenario::Hit || scenario == Scenario::SecondHit || scenario == Scenario::Combo ||
			scenario == Scenario::FastHit || scenario == Scenario::LateHit ||
			scenario == Scenario::CrossHit || scenario == Scenario::RushHit) cfg.m_PredictWeapons = true;
		auto *p = m_Sim.GetCharacterById(ctx.id);
		if(!p) return {};
		p->m_CanMoveInFreeze = false;
		m_Work.points[m_Work.n++] = p->Core()->m_Pos;
		unsigned causes = ctx.pulls > 1 ? Multi | Pull : (ctx.pulls ? (unsigned)Pull : 0u);
		int peak = 0, contacts = 0, swingRisk = 0;
		const bool swingGuard = g_Config.m_ClAvoidAntiSwing && !ctx.pulls && ctx.hammer < 0;
		bool firstHookEnded = false;
		const int margin = g_Config.m_ClAvoidSafetyMargin;
		const bool momentum = g_Config.m_ClAvoidMomentumControl;
		bool quiet = !ctx.impact && !ctx.pulls;
		bool uncertain = ctx.impact || ctx.nearCount || ctx.pulls || scenario != Scenario::Hold;
		Result terminal{};
		int end = horizon;
		for(int t = 0; t < end; ++t)
		{
			if(Clock::now() >= ctx.deadline) return {};
			const auto *k = p->Core();
			if(m_Sim.Collision()->IsSpeedup(m_Sim.Collision()->GetPureMapIndex(k->m_Pos))) causes |= Speedup;
			auto in = input;
			// Continue the last input. Never consume events outside the plan
			// or let a 51-tick sentinel become a real hook or turn.
			Write(in, avoid::At(plan, std::min(t, horizon-1)));
			m_Sim.m_AvoidTeleport = false;
			m_Sim.m_AvoidHammerHit = false;
			p->OnDirectInput(&in);
			if(scenario == Scenario::SecondHit)
				PeerInputs(m_Sim, *p, Scenario::Hit, t, ctx.secondHammer);
			else
				PeerInputs(m_Sim, *p, scenario, t, ctx.hammer, ctx.secondHammer, same);
			++m_Sim.m_GameTick;
			p->OnPredictedInput(&in);
			m_Sim.Tick(); // TickDeferred performs Move and Quantize in upstream order.
			p = m_Sim.GetCharacterById(ctx.id);
			if(!p)
			{
				if(t < horizon) return {t, true, Death, 0, true};
				terminal.uncertain = true;
				terminal.future = 9000;
				return terminal;
			}
			k = p->Core();
			if(!t){m_Work.firstVelocity=k->m_Vel;m_Work.firstPosition=k->m_Pos;}
			uncertain |= m_Sim.m_AvoidTeleport || k->m_NewHook;
			if(t < horizon)
			{
				m_Work.gap[m_Work.n] = m_Sim.m_AvoidTeleport;
				m_Work.points[m_Work.n++] = k->m_Pos;
			}
			if(m_Work.hook && (!in.m_Hook || m_Sim.m_AvoidTeleport)) firstHookEnded = true;
			if(!firstHookEnded && t < horizon && in.m_Hook && (k->m_HookState == HOOK_FLYING || k->m_HookState == HOOK_GRABBED))
			{
				m_Work.tip = k->m_HookPos;
				m_Work.hook = true;
			}
			quiet &= !m_Sim.m_AvoidAmbiguous && !m_Sim.m_AvoidTeleport && !k->m_NewHook;
			if(m_Sim.m_AvoidPush) causes |= Push;
			if(m_Sim.m_AvoidHammerHit) { causes |= Hammer; ++contacts; }
			if(!k->m_AttachedPlayers.empty()) causes |= Pull;
			if(k->m_AttachedPlayers.size() > 1) causes |= Multi;
			auto hazard = Hazard(*p);
			// DDNet handles tiles before deferred movement. At the final position,
			// check the next tile contact even when no further physics tick fits.
			if(!hazard && t+1 == end && !k->m_Invincible && !k->m_Super)
			{
				auto *map = m_Sim.Collision();
				const int at = map->GetPureMapIndex(k->m_Pos);
				unsigned contact = Tile(map->GetTileIndex(at)) | Tile(map->GetFrontTileIndex(at));
				// Use the detached world's team switch state, just as HandleTiles
				// would on the next tick. A disabled switch or zero-duration
				// regular freeze must not cause a spurious last-tick alarm.
				const unsigned switchContact = Tile(map->GetSwitchType(at)) & (Freeze | Deep | Live);
				if(switchContact && p->Team() != p->TeamsCore()->TeamSuper())
				{
					const int number = map->GetSwitchNumber(at);
					const auto &switches = m_Sim.Switchers();
					if(number == 0 || (number < (int)switches.size() && switches[number].m_aStatus[p->Team()]))
						if(switchContact != Freeze || map->GetSwitchDelay(at) > 0) contact |= switchContact;
				}
				if(k->m_FreezeStart >= m_Sim.GameTick()+1-m_Sim.GameTickSpeed()) contact &= ~Freeze;
				if(contact) { hazard = contact; uncertain = true; }
			}
			const bool unknown = uncertain || m_Sim.m_AvoidAmbiguous || m_Sim.m_AvoidTeleport;
			if(t >= horizon)
			{
				terminal.uncertain |= unknown;
				if(hazard)
				{
					terminal.uncertain = true;
					terminal.settled = false;
					terminal.future = 6000 + (end-t)*120;
					return terminal;
				}
				if(t+1 == end)
				{
					const int risk = Risk(*p, margin, momentum, ctx);
					terminal.future = risk/2 + (!p->IsGrounded() ? 6 : 0);
					terminal.uncertain |= risk > 40;
					return terminal;
				}
				continue;
			}
			if(hazard)
				return {t, true, hazard | causes | (k->m_Vel.y > 0.5f ? Fall : Fly), peak, unknown};
			if((t & 3) == 3 || t == horizon-1)
			{
				const int risk = Risk(*p, margin, momentum, ctx);
				peak = std::max(peak, risk);
				if(swingGuard && in.m_Hook && k->m_HookState == HOOK_GRABBED && k->HookedPlayer() < 0)
				{
					const vec2 rope = k->m_HookPos-k->m_Pos;
					const float tangent = std::abs(rope.x*k->m_Vel.y-rope.y*k->m_Vel.x)/std::max(1.f,length(rope));
					if(tangent > 2.f) swingRisk = std::max(swingRisk, Risk(*p, g_Config.m_ClAvoidHookSafetyMargin, true, ctx));
				}
				if(t == horizon-1)
				{
					const bool grounded = p->IsGrounded();
					const bool spent = (k->m_Jumped & 2) && !k->m_EndlessJump;
					int tail = risk + swingRisk/2 + peak/3 + (!grounded ? 9 : 0) + (spent ? 14 : 0);
					if(momentum && !grounded) tail += (int)std::min(80.f, length(k->m_Vel));
					if(k->m_HookState == HOOK_RETRACTED) tail += 8;
					if(g_Config.m_ClAvoidAntiCombo && g_Config.m_ClAvoidAntiHammer)
						tail += 24*contacts + (contacts > 1 ? 60 : 0);
					if(g_Config.m_ClAvoidAntiBounce && (causes & Push) && !grounded)
						tail += (int)std::min(80.f, 3.f*length(k->m_Vel));
					Result result{horizon, true, 0, tail, unknown || risk > 40};
					result.settled = grounded && std::abs(k->m_Vel.x) < 0.6f &&
						quiet && !(causes & (Pull | Hammer | Push | Speedup));
					if(!futureTicks || result.settled) return result;
					terminal = result;
					end += std::clamp(futureTicks, 5, 15);
					++ctx.tails;
				}
			}
		}
		return {};
	}
	void Sample(float us, float frame, int runs, int previews, int tails)
	{
		m_Times[m_Cursor] = us;
		m_Cursor = (m_Cursor + 1) % (int)m_Times.size();
		m_Size = std::min(m_Size+1, (int)m_Times.size());
		if(m_Size < 16 || m_Cursor % 16 == 0)
		{
			auto sorted = m_Times;
			std::sort(sorted.begin(), sorted.begin()+m_Size);
			m_Avg = 0;
			for(int i = 0; i < m_Size; ++i) m_Avg += sorted[i] / m_Size;
			m_P95 = sorted[(m_Size*95-1)/100];
			m_P99 = sorted[(m_Size*99-1)/100];
#if defined(__linux__)
			struct rusage usage{};
			if(getrusage(RUSAGE_SELF, &usage) == 0) m_Peak = usage.ru_maxrss / 1024;
#endif
		}
		std::snprintf(m_Perf, sizeof(m_Perf), "%d runs (%d short, %d tail) | %.2f ms | avg %.2f p95 %.2f p99 %.2f | %.0f FPS | peak %ld MiB",
			runs, previews, tails, us/1000, m_Avg/1000, m_P95/1000, m_P99/1000, 1.f/std::max(frame, 0.0001f), m_Peak);
	}

public:
	// Estimate external impulses only from consecutive snapshots that agree
	// with a one-tick replay of the actual outgoing command.
	struct Impulses
	{
		int id=-1,tick=-1,last=-1,period=0;
		bool verified=false,invalid=false;
		vec2 pos{},vel{},force{};
		bool Observe(CCharacter &self,int now)
		{
			if(!g_Config.m_ClAvoidAntiPush || id!=self.GetCid() || now<tick ||
				now-tick>3 || distance(pos,self.GetPos())>96.f)
			{
				*this={};
				return false;
			}
			// Multiple packets may be evaluated for the same snapshot. A
			// correction cannot be measured as a new impulse, but it does not
			// erase an independently confirmed cadence. Rebase in Brace.
			if(now==tick)return period>0 && now-last<period;
			if(invalid || now!=tick+1 || distance(pos,self.GetPos())>2.f)
			{
				if(now-last>12){last=-1;period=0;force={};}
				else if(period && now-last>=period)period=0;
				return false;
			}
			const vec2 delta=self.Core()->m_Vel-vel;
			if(length(delta)>2.f)
			{
				const int dt=now-last;
				period=last>=0 && dt<=12 && dot(delta,force)>0.8f*length(delta)*length(force)?dt:0;
				last=now;
				force=delta;
			}
			if(period && now-last>=period)period=0;
			return period>0;
		}
	};
	static bool Brace(Impulses &history,CGameWorld &source,CGameWorld &sim,CCharacter &self,
		CNetObj_PlayerInput &out,bool allowAim,Clock::time_point end,const Path *nominal=nullptr)
	{
		const int tick=source.GameTick(),id=self.GetCid();
		const auto original=out;
		const bool repeat=history.Observe(self,tick);
		history.verified=false;
		if(!g_Config.m_ClAvoidAntiPush || !g_Config.m_ClAvoidAutoMove || !g_Config.m_ClAvoidAutoBrake)return false;
		// An upward launch may leave too little time to fire a ground
		// anchor once the next pulse arrives. Check the actual arc first.
		const bool launch=history.last>=0 && tick-history.last<8 && history.force.y<-3.f &&
			self.Core()->m_Vel.y<-2.f && g_Config.m_ClAvoidAntiCeiling;
		// Ground friction often stops a fast shove sooner than walking
		// backwards. Once it has slowed, recover a reserve for another
		// hit. Only use fresh measured force and a nearby enabled tile.
		const int side=history.force.x>0?1:history.force.x<0?-1:0;
		bool edge=false;
		if(side && history.last>=0 && tick-history.last<=3 && !launch &&
			self.IsGrounded() && !original.m_Direction && !original.m_Jump &&
			std::abs(history.force.x)>2.f && std::abs(history.force.y)<2.f)
		{
			const auto *k=self.Core();
			const float vx=side*k->m_Vel.x;
			const float accel=std::max(.1f,float(k->m_Tuning.m_GroundControlAccel));
			const float friction=std::clamp(float(k->m_Tuning.m_GroundFriction),0.f,.99f);
			if(vx>=-accel && vx*(1.f-friction)<=accel)
			{
				auto *map=source.Collision();
				const int at=map->GetPureMapIndex(self.GetPos());
				const int col=at%map->GetWidth();
				const float gap=side*((col+(side>0?1:0))*32.f-k->m_Pos.x);
				const float drift=std::abs(history.force.x)*friction/(1.f-friction);
				if(col+side>=0 && col+side<map->GetWidth() && gap>=0.f && gap<=std::min(28.f,drift+4.f))
					edge=Enabled((Tile(map->GetTileIndex(at+side))|Tile(map->GetFrontTileIndex(at+side))) & (Freeze|Deep|Live));
			}
		}
		if(!repeat && !launch && !edge && nominal && nominal->n>1 && !nominal->gap[1])
		{
			history.invalid=false;
			history.pos=nominal->firstPosition;history.vel=nominal->firstVelocity;
			history.tick=tick;history.id=id;
			return false;
		}
		// Cover two observed intervals, including a delayed final tile contact.
		int lead=4;
#ifdef LEGION_OFFLINE_SEARCH
		lead=LegionProbeLead();
#endif
		const int n=repeat?std::clamp(history.period*2+lead,12,26):launch?20:edge?10:1;
		vec2 pos{},vel{};
		auto run=[&](CNetObj_PlayerInput in,bool impulse,bool hook,int pulse=0){
			if(Clock::now()>=end)return -1;
			sim.CopyWorldAvoid(&source);
			sim.m_AvoidTargetId=sim.m_LocalClientId=id;
			auto &cfg=sim.m_WorldConfig;
			cfg.m_PredictEvents=false;
			cfg.m_PredictTiles=cfg.m_PredictDDRace=true;
			cfg.m_PredictFreeze=1;
			for(int t=0;t<n;++t)
			{
				auto *actor=sim.GetCharacterById(id);
				if(!actor || Clock::now()>=end)return -1;
				if(t && impulse && (repeat ? (tick+t-history.last)%history.period==0 :
					t==std::max(1,4-(tick-history.last))))actor->AddVelocity(history.force);
				if(pulse && t>=pulse)in.m_Direction=0;
				if(t && hook)in.m_Hook=1;
				actor->OnDirectInput(&in);
				++sim.m_GameTick;
				actor->OnPredictedInput(&in);
				sim.Tick();
				actor=sim.GetCharacterById(id);
				if(!actor || sim.m_AvoidTeleport || sim.m_AvoidAmbiguous ||
					(hook && actor->Core()->HookedPlayer()>=0))return -1;
				if(!t){pos=actor->GetPos();vel=actor->Core()->m_Vel;}
				if(const auto danger=Hazard(*actor);danger && Enabled(danger|Push))return t;
			}
			return n;
		};
		const int base=run(original,repeat || launch || edge,false);
		if(base<0)return false;
		history.invalid=false;
		history.pos=pos;history.vel=vel;history.tick=tick;history.id=id;
		if(base==n && !edge)return false;
		const int away=history.force.x>0?-1:history.force.x<0?1:0;
		bool changed=false;
		int best=base;
		auto check=[&](CNetObj_PlayerInput in,bool hook){
			const int safe=run(in,true,hook);
			// Never trade safety without the assumed impulse for a better
			// hypothetical outcome. A timeout is not a successful replay.
			if(safe<=best || run(in,false,hook)!=n)return;
			history.pos=pos;history.vel=vel;
			out=in;best=safe;changed=true;
		};
		auto brake=original;
		brake.m_Direction=away;
		// If velocity has already reversed, braking against the last
		// impulse would speed up the drift away from a floor anchor.
		if(launch && self.Core()->m_Vel.x*away>1.f)brake.m_Direction=-away;
		// Probe a bounded pulse with and without the projected force.
		// No latch: the next input is always evaluated from scratch.
		if((edge || (repeat && !launch && self.IsGrounded())) && away && !original.m_Direction)
		{
			for(int pulse:{1,2,3,4})
			{
				if(Clock::now()>=end)break;
				if(run(brake,true,false,pulse)!=n || run(brake,false,false,pulse)!=n)continue;
				history.pos=pos;history.vel=vel;
				history.verified=true;
				out=brake;
				return true;
			}
		}
		if(base==n || (!repeat && !launch))return false;
		// An air jump replaces vertical speed. Only spend it when it
		// actually brakes a launch, and only after checking both futures.
		const auto *body=self.Core();
		const bool capRise=launch && g_Config.m_ClAvoidAutoJump && g_Config.m_ClAvoidSmartDoubleJump &&
			!original.m_Jump && !self.IsGrounded() && !(body->m_Jumped&3) &&
			body->m_Vel.y+float(body->m_Tuning.m_Gravity)<-float(body->m_Tuning.m_AirJumpImpulse);
		if(capRise)
		{
			auto limit=brake;
			limit.m_Jump=1;
			check(limit,false);
		}
		if(!launch && original.m_Direction!=away)check(brake,false);
		if(best<n && !launch && original.m_Direction && away) {auto stop=original;stop.m_Direction=0;check(stop,false);}
		if(best<n && allowAim && self.Core()->HookedPlayer()<0 && g_Config.m_ClAvoidAutoHook &&
			g_Config.m_ClAvoidSmartHook && g_Config.m_ClAvoidAutoAim && g_Config.m_ClAvoidSmartHookRelease)
		{
			// On upward impacts keep a downward terrain attachment, or aim
			// at the floor just beyond the hook's launch offset. A vertical
			// ray can start inside the ground when the character is low.
			if(launch)
			{
				auto catchFall=brake;
				const auto *k=self.Core();
				catchFall.m_Hook=k->m_HookState==HOOK_IDLE ||
					(k->m_HookState==HOOK_GRABBED && k->m_HookPos.y>k->m_Pos.y);
				const int side=away?away:k->m_Vel.x>0?-1:1;
				// A held terrain hook ignores aim until released. Do not
				// spend the remaining budget replaying identical casts.
				const bool held=catchFall.m_Hook && k->m_HookState==HOOK_GRABBED;
				// Lead a short floor cast by two ticks of lateral drift.
				// An existing terrain grab makes all alternate aims equivalent.
				const int leadX=std::clamp(int(8.f*k->m_Vel.x),-180,180);
				bool vertical=false;
				for(int x:{0,leadX,side*320,-side*320})
				{
					if(!x && vertical)continue;
					vertical=true;
					if(best==n || Clock::now()>=end)break;
					if(!held)catchFall.m_TargetX=x;
					if(!held)catchFall.m_TargetY=x?std::clamp(int(4.f*(self.GetProximityRadius()+std::abs(k->m_Vel.y))),60,300):400;
					check(catchFall,true);
					if(best<n && capRise)
					{
						auto limit=catchFall;
						limit.m_Jump=1;
						check(limit,true);
					}
					if(held)break;
				}
			}
			for(int y:{1200,240,75,-200})
			{
				if(Clock::now()>=end || best==n)break;
				auto anchor=brake;
				anchor.m_TargetX=(away?away:1)*300;anchor.m_TargetY=y;
				const auto *k=self.Core();
				anchor.m_Hook=k->m_HookState==HOOK_IDLE || (k->m_HookState==HOOK_GRABBED &&
					k->m_HookPos.y>k->m_Pos.y && history.force.y<0.f);
				if(anchor.m_Hook && k->m_HookState==HOOK_GRABBED && launch)break;
				check(anchor,true);
			}
		}
		if(launch && best<n && original.m_Direction!=away)check(brake,false);
		history.verified=changed && best==n;
		return changed;
	}

private:
	Impulses m_Impulses;
public:
	const char *Status() const { return m_Status; }
	const char *Performance() const { return m_Perf; }
	void Reset()
	{
		m_Impulses={};
		if(m_LastId < 0 && !m_Drawing) return;
		m_Holding = m_HavePlan = m_Drawing = false;
		m_ReturnUntil = -1;
		m_PullTicks = 0;
		m_ImpactUntil = -1;
		m_EdgePushDir = m_ImpulseDir = 0;
		m_ExpectedValid = m_SteeringOnly = false;
		m_LastId = -1;
		m_Sim.Clear();
		std::snprintf(m_Status, sizeof(m_Status), "Avoid | Idle");
		m_Perf[0] = 0;
	}

	bool SteeringOnly() const { return m_SteeringOnly; }

	bool Override(CGameWorld &source, int id, CNetObj_PlayerInput &input, int lead = 0, float frame = 0.016f, bool fireChanged = false, CAiBudget *budget = nullptr,
		Clock::time_point cutoff = Clock::time_point::max(), bool observeRescue = false)
	{
		CAiBudget::Scope charge(budget, CAiBudget::Avoid, source.GameTick(), frame);
		const auto start = Clock::now();
		auto *local = source.GetCharacterById(id);
		const bool bot = cutoff != Clock::time_point::max();
		if((!bot && !g_Config.m_ClAvoid) || !local || !source.Collision() || Hazard(*local))
		{
			Reset();
			return false;
		}
		const auto *k = local->Core();
		const Action manual = Read(input);
		m_Base.hook = m_Selected.hook = false;
		const bool next = id == m_LastId && source.GameTick() == m_LastTick+1;
		// Retain a held edge only while the same strip is actually present.
		// Network corrections, row transitions and releases invalidate it.
		const bool corrected = next && m_ExpectedValid && distance(m_ExpectedPos,k->m_Pos)>4.f;
		auto lateral = [&](int dir, float range) {
			auto *map = source.Collision();
			const int at = map->GetPureMapIndex(k->m_Pos);
			const int col = at % map->GetWidth();
			const float edge = (col+(dir>0?1:0))*32.f;
			if(!dir || col+dir<0 || col+dir>=map->GetWidth() || std::abs(edge-k->m_Pos.x)>range)
				return false;
			const unsigned tile = Tile(map->GetTileIndex(at+dir)) | Tile(map->GetFrontTileIndex(at+dir));
			return ((tile & Freeze) && g_Config.m_ClAvoidAntiFreeze) ||
				((tile & Deep) && g_Config.m_ClAvoidAntiDeepFreeze) ||
				((tile & Live) && g_Config.m_ClAvoidAntiLiveFreeze);
		};
		if(corrected)
		{
			m_HavePlan=false;
			m_Holding=false;
			m_ReturnUntil=m_ImpactUntil=-1;
			m_PullTicks=0;
		}
		if(!g_Config.m_ClAvoidAntiPush || manual.dir != m_EdgePushDir || corrected ||
			(!next && (id != m_LastId || source.GameTick() != m_LastTick)) || !lateral(m_EdgePushDir,12.f))
			m_EdgePushDir = 0;
		Context ctx{id};
		ctx.impact = next && m_ExpectedValid && !corrected && distance(m_Expected, k->m_Vel) >
			3.5f;
		float pullX = 0;
		bool leftPull = false, rightPull = false;
		float nearest = 112.f, second = 112.f;
		for(int j = 0; j < MAX_CLIENTS; ++j)
		{
			auto *p = source.GetCharacterById(j);
			if(!p || j == id || !p->CanCollide(id)) continue;
			if(p->Core()->HookedPlayer() == id)
			{
				++ctx.pulls;
				const vec2 delta = p->Core()->m_Pos - k->m_Pos;
				leftPull |= delta.x < -1.f;
				rightPull |= delta.x > 1.f;
				pullX += delta.x / std::max(1.f, length(delta));
			}
			const auto offset=p->Core()->m_Pos-k->m_Pos;
			const float dist=length(offset);
			if(dist>=112.f)continue;
			++ctx.nearCount;
			if(p->GetActiveWeapon()!=WEAPON_HAMMER || p->HammerHitDisabled())continue;
			const float closing = distance(k->m_Pos + k->m_Vel*3.f, p->Core()->m_Pos + p->Core()->m_Vel*3.f);
			const float priority = std::min(dist, closing) + 2.f*std::clamp(p->AvoidReload(),0,10);
			if(priority < second)
			{
				if(priority < nearest)
				{
					second = nearest;
					ctx.secondHammer = ctx.hammer;
					nearest = priority;
					ctx.hammer = j;
				}
				else
				{
					second = priority;
					ctx.secondHammer = j;
				}
			}
		}
		// Velocity can arrive a tick after contact or after the peer leaves range.
		// Require motion toward the actual hazard in the DDNet replay below.
		const float externalX = k->m_Vel.x - m_Expected.x;
		const bool observedPush = g_Config.m_ClAvoidAntiPush && next && m_ExpectedValid &&
			!corrected && !ctx.pulls && ctx.hammer < 0 && std::abs(externalX) >= 0.6f;
		if(!ctx.pulls) m_PullTicks = 0;
		else if(next) m_PullTicks = std::min(100, m_PullTicks + 1);
		else if(id != m_LastId || source.GameTick() != m_LastTick) m_PullTicks = 1;
		avoid::Options o;
		o.microCounter = g_Config.m_ClAvoidMicroCounter;
		o.opposed = leftPull && rightPull && g_Config.m_ClAvoidAntiPull && g_Config.m_ClAvoidMultiPullDefense;
		o.dragging = g_Config.m_ClAvoidAntiDrag && g_Config.m_ClAvoidAntiPull && m_PullTicks >= 3;
		o.mode = std::clamp(g_Config.m_ClAvoidMode, 0, 4);
		o.move = g_Config.m_ClAvoidAutoMove;
		o.jump = g_Config.m_ClAvoidAutoJump;
		o.brake = g_Config.m_ClAvoidAutoBrake;
		if(!o.move || !o.brake || ctx.pulls || ctx.impact || observedPush || ctx.hammer>=0)
			m_EdgePushDir = 0;
		if(m_EdgePushDir)
		{
			o.pushDir = -m_EdgePushDir;
			o.pushEdge = o.pushLatched = true;
			o.pushStop = !lateral(m_EdgePushDir,4.f) || (k->m_Pos.x-m_EdgePushStart)*o.pushDir >= 1.f || k->m_Vel.x*o.pushDir>0.5f;
			// Counter airborne drift only if the held direction followed
			// by neutral survives a complete replay.
			o.damp = !local->IsGrounded() && k->m_Vel.x*o.pushDir >
				(manual.hook && k->m_HookState == HOOK_GRABBED && k->HookedPlayer() < 0 ? 0.75f : 1.5f);
		}
		// A repeated impulse may arrive before the next snapshot. At the
		// last few pixels require the observed velocity to point into
		// the strip; still verify the complete counter-pulse in Simulate.
		// Finish at most one more verified tick of a two-tick pulse.
		// If velocity reversed, or the player steers, relinquish it now.
		if(m_ImpulseDir && next && !corrected && !manual.dir && !ctx.pulls && ctx.hammer<0 &&
			o.move && o.brake && g_Config.m_ClAvoidAntiPush && local->IsGrounded() &&
			k->m_Vel.x*m_ImpulseDir<-.6f && lateral(-m_ImpulseDir,4.f))
		{
			o.pushDir = m_ImpulseDir;
			o.pushLatched = true;
		}
		m_ImpulseDir = 0;
		if(observedPush && !manual.dir && o.move && o.brake && local->IsGrounded() &&
			std::abs(externalX)>=1.f && externalX*k->m_Vel.x>0.f &&
			lateral(externalX>0.f?1:-1,std::min(6.f,std::abs(externalX)+2.f)))
		{
			o.pushDir = externalX>0.f?-1:1;
			o.pushLatched = true;
			o.repeat = std::abs(k->m_Vel.x)>2.f;
		}
		o.hook = g_Config.m_ClAvoidAutoHook;
		o.aim = g_Config.m_ClAvoidAutoAim && !(input.m_Fire & 1) && !fireChanged;
		o.release = g_Config.m_ClAvoidSmartHookRelease;
		o.smart = g_Config.m_ClAvoidSmartHook;
		o.rehook = g_Config.m_ClAvoidSmartRehook;
		o.lock = g_Config.m_ClAvoidHookLock;
		o.manualHookPriority = avoid::PlayerHookPriority(g_Config.m_ClAvoidManualHookPriority,
			manual.hook, k->m_HookState == HOOK_GRABBED, k->HookedPlayer(), id) &&
			source.GetCharacterById(k->HookedPlayer()) != nullptr;
		if(o.manualHookPriority)
		{
			// Keep movement, braking and jumping available; remove all
			// automatic hook actions while the user holds a player attachment.
			o.hook = o.aim = o.release = o.rehook = o.smart = false;
		}
		o.attached = k->m_HookState == HOOK_GRABBED && k->HookedPlayer() < 0;
		o.reserve = g_Config.m_ClAvoidHookReserve;
		o.stability = g_Config.m_ClAvoidHookStability;
		o.releaseBias = g_Config.m_ClAvoidReleaseSensitivity;
		o.rehookBias = g_Config.m_ClAvoidRehookSensitivity;
		o.swing = g_Config.m_ClAvoidAntiSwing && o.attached && std::abs(k->m_Vel.x)>2.f;
		o.twice = g_Config.m_ClAvoidSmartDoubleJump;
		o.momentum = g_Config.m_ClAvoidMomentumControl;
		o.sensitivity = g_Config.m_ClAvoidSensitivity;
		if(std::abs(k->m_Vel.x) > 0.6f) o.brakeDir = k->m_Vel.x > 0 ? -1 : 1;
		if(g_Config.m_ClAvoidAntiPull && std::abs(pullX) > 0.1f)
			o.counter = pullX > 0 ? -1 : 1;
		o.lifting = manual.hook && (k->m_Vel.y < -0.5f ||
			(k->m_HookState == HOOK_GRABBED && k->m_HookPos.y < k->m_Pos.y));
		// Once the jump edge has fired, releasing the hook cannot undo
		// the impulse. Include the ascent even when starting from rest.
		o.jointLaunch = !bot && manual.jump && manual.hook && !(k->m_Jumped & 1) &&
			(local->IsGrounded() || !(k->m_Jumped & 2));
		const bool busy = frame > 0.023f || m_P95 > 3800;
		const int leadTicks = g_Config.m_ClAvoidPingCompensation ? std::clamp(lead, 0, 10) : 0;
		const bool close = Risk(*local, g_Config.m_ClAvoidSafetyMargin, o.momentum, ctx) > 0;
		const bool pressure = ctx.pulls || ctx.impact || close || ctx.nearCount;
		const int budgets[] = {12, 28, 64, busy ? 14 : (pressure ? 52 : 24), 96};
		const int times[] = {1400, 3200, 6800, busy ? 1600 : (pressure ? 5200 : 2400), 10000};
		const int maxRuns = g_Config.m_ClAvoidSimulationBudget;
		ctx.limit = std::min(maxRuns, budgets[o.mode]);
		int us = std::min(g_Config.m_ClAvoidBudgetUs, times[o.mode]);
		if(o.mode==3 && (g_Config.m_ClAvoidDummyMode || g_Config.m_ClAvoidMainMode ||
			g_Config.m_ClLegionMode2 || g_Config.m_ClLegionMode3 || g_Config.m_ClAvoidAirHold))
			us=std::min(us,frame>0.0185f?1400:pressure?2600:1800);
		ctx.deadline = std::min(std::min(cutoff,charge.Deadline()), start + std::chrono::microseconds(us));
		const int depth[] = {8, 14, 22, busy ? 10 : 16, g_Config.m_ClAvoidPrediction};
		o.horizon = g_Config.m_ClAvoidPrediction;
		if(g_Config.m_ClAvoidAutoPrediction)
		{
			const int extra = (int)std::min(18.f, length(k->m_Vel)*0.8f) + (close ? 4 : 0) +
				(ctx.pulls || ctx.impact ? 6 : 0) + std::min(3, ctx.nearCount) +
				(k->m_HookState > HOOK_IDLE ? 3 : 0) + ((k->m_Jumped & 2) ? 2 : 0) +
				(k->m_Vel.y > 2 ? 2 : 0) + leadTicks - (busy ? 4 : 0);
			o.horizon = std::clamp(depth[o.mode] + extra, 5, 50);
			if(o.jointLaunch)
			{
				const float impulse = local->IsGrounded() ? k->m_Tuning.m_GroundJumpImpulse : k->m_Tuning.m_AirJumpImpulse;
				const int ascent = (int)std::ceil(impulse / std::max(0.1f, (float)k->m_Tuning.m_Gravity));
				o.horizon = std::max(o.horizon, std::clamp(ascent + 2, 1, 50));
			}
		}
		// Releasing a rescue hook can look safe just because climbing reduces
		// the next adaptive horizon. Verify free flight for a longer interval
		// before relinquishing it. A safe baseline still returns immediately.
		const bool releasing = next && !corrected && (m_Manual.hook || (m_HavePlan && m_Plan.action.hook)) && !manual.hook &&
			g_Config.m_ClAvoidSmartHookRelease && g_Config.m_ClAvoidAutoHook &&
			k->m_HookState == HOOK_GRABBED && k->HookedPlayer() < 0;
		const int releaseGuard = releasing && g_Config.m_ClAvoidAutoPrediction ? 8 : 0;
		o.horizon = std::min(50, o.horizon + releaseGuard + (o.dragging && g_Config.m_ClAvoidAutoPrediction ? 4 : 0));
		// The outer bot scope owns this slice, including every world copy.
		if(bot)
		{
			const bool airborne = !local->IsGrounded() &&
				(manual.hook || k->m_HookState==HOOK_GRABBED || (k->m_Jumped & 2));
			const int window = airborne ? (busy ? 14 : 22) : ctx.pulls>1 ? 14 : busy ? 8 : 10;
			o.horizon = std::min(o.horizon, window);
			ctx.limit = std::min(ctx.limit, 12);
		}
		const int react = std::clamp(releaseGuard + g_Config.m_ClAvoidReactionThreshold + (o.sensitivity-50)/6 +
			leadTicks + (o.mode == 2 ? 6 : o.mode == 0 ? -4 : 0) + (pressure ? 2 : 0), 1, 50);
		o.reuse = m_HavePlan && next && !ctx.impact && avoid::Compatible(manual, m_Manual);
		if(o.reuse)
		{
			o.prior = avoid::Shift(m_Plan);
			auto &a = o.prior.action;
			if(!a.hook) { a.x = manual.x; a.y = manual.y; }
			if((o.manualHookPriority && !avoid::KeepsManualHook(o.prior, manual)) ||
				((!o.rehook || !o.aim || !o.hook || !o.release) && (o.prior.third < 50 || o.prior.refire < 50)) ||
				(!o.move && (a.dir != manual.dir || o.prior.turn < 50 || o.prior.settle < 50)) ||
				(!o.jump && (a.jump != manual.jump || o.prior.release)) ||
				(!o.twice && o.prior.release == 3) ||
				(!o.hook && (a.hook != manual.hook || o.prior.refire < 50)) ||
				(!o.release && (a.hook != manual.hook || o.prior.drop < 50 || o.prior.detach < 50)) ||
				(!o.aim && (a.x != manual.x || a.y != manual.y || o.prior.refire < 50)))
				o.reuse = false;
		}

		if(!next && (id != m_LastId || source.GameTick() != m_LastTick)) m_ImpactUntil = -1;
		if(ctx.impact && ctx.nearCount) m_ImpactUntil = source.GameTick()+4;
		const bool bounce = g_Config.m_ClAvoidAntiBounce && g_Config.m_ClAvoidAntiPush &&
			source.GameTick() <= m_ImpactUntil;
		const bool combo = g_Config.m_ClAvoidAntiCombo && g_Config.m_ClAvoidAntiHammer && ctx.hammer >= 0;
		std::array<Scenario, 16> scenarios{Scenario::Hold};
		int count = 1;
		// Reserve room for baseline and at least three responses when possible.
		const int scenarioLimit = std::clamp(ctx.limit / 4, 1, (int)scenarios.size());
		// Reserve a joint replay before low-priority variations can fill
		// the budget. A held pull continues through the simulated hit.
		auto include = [&](Scenario s) {
			if(count<scenarioLimit && std::find(scenarios.begin(),scenarios.begin()+count,s)==scenarios.begin()+count)
				scenarios[count++]=s;
		};
		if(!bot && ctx.pulls && ctx.hammer>=0 && g_Config.m_ClAvoidAntiHammer && g_Config.m_ClAvoidAntiPull)
			include(combo && ctx.secondHammer>=0 ? Scenario::Combo : Scenario::Hit);
		if(ctx.pulls && g_Config.m_ClAvoidAntiPull)
		{
			include(Scenario::Release);
			if(ctx.pulls > 1 && g_Config.m_ClAvoidMultiPullDefense)
			{
				include(Scenario::Split);
				include(Scenario::SplitOther);
			}
			if(o.dragging) include(Scenario::LateRelease);
			if(o.mode != 0) include(Scenario::Reverse);
			if(o.dragging && o.mode != 0 && ctx.hammer < 0 && m_PullTicks >= 8 && ctx.limit >= 36)
				include(Scenario::DragTurn);
		}
		if(ctx.hammer >= 0 && g_Config.m_ClAvoidAntiHammer)
		{
			// With two strikers, bracket an immediate attack and a staggered pair
			// inside the normal budget, before adding less urgent single swings.
			include(ctx.secondHammer >= 0 && ctx.limit < 42 ? Scenario::FastHit : Scenario::Hit);
		}
		if(ctx.secondHammer >= 0 && g_Config.m_ClAvoidAntiHammer && o.mode != 0) {
			if(combo) { include(Scenario::Combo); include(Scenario::CrossHit); }
			include(Scenario::SecondHit);
		}
		if(ctx.nearCount && g_Config.m_ClAvoidAntiPush && o.mode != 0)
		{
			include(Scenario::Approach);
			if(ctx.nearCount > 1 && !combo && !ctx.pulls) include(Scenario::Squeeze);
		}
		if(combo && ctx.secondHammer < 0 && o.mode != 0) include(Scenario::RushHit);
		if(ctx.hammer >= 0 && g_Config.m_ClAvoidAntiHammer && o.mode != 0 &&
			(ctx.secondHammer < 0 || ctx.limit >= 42))
		{
			include(Scenario::FastHit);
			if(o.horizon >= 6) include(Scenario::LateHit);
		}
		m_Base.n = m_Selected.n = 0;
		m_Danger = m_Verified = false;
		int tth = -1;
		unsigned cause = 0;
		bool emergency = false;
		int baselineFloor = 0;
		Scenario critical = Scenario::Hold;
		int futureTicks = 0;
		bool fullOnly = false;
		// Track the last quiet position only for neutral horizontal input.
		// Never carry it across a teleport, a tick gap or a manual departure.
		const bool neutral = !manual.dir && !manual.jump && !manual.hook;
		const bool stationary = local->IsGrounded() && std::abs(k->m_Vel.x) < 0.6f;
		if((!next && (id != m_LastId || source.GameTick() != m_LastTick)) || !neutral || std::abs(k->m_Pos.x-m_HoldX) > 96.f ||
			!g_Config.m_ClAvoidPositionHold) m_Holding = false;
		const bool allowReturn = !bot && g_Config.m_ClAvoidAutoReturn && g_Config.m_ClAvoidPositionHold &&
			g_Config.m_ClAvoidAntiPull && o.move && o.brake && neutral && !fireChanged && !(input.m_Fire & 1);
		if(!m_Holding || !allowReturn || std::abs(k->m_Pos.y-m_HomeY) > 24.f)
			m_ReturnUntil = -1;
		if(neutral && g_Config.m_ClAvoidPositionHold &&
			(!m_Holding || (stationary && !ctx.pulls && !ctx.impact && source.GameTick() > m_ReturnUntil)))
		{
			m_HoldX = k->m_Pos.x;
			m_HomeY = k->m_Pos.y;
			m_Holding = true;
		}
		if(allowReturn && ctx.pulls && local->IsGrounded() && m_PullTicks >= 3 &&
			std::abs(k->m_Pos.y-m_HomeY) <= 2.f)
			m_ReturnUntil = source.GameTick()+24;
		bool holding = false, tracking = false, drift = false;
		float goal = k->m_Pos.x;
		auto eval = [&](Plan plan, int index, int horizon) -> Result {
			Result worst{};
			int deviation = 0;
			int nominal = 0, passed = 0, total = 0, future = 0, combinedRisk = 0;
			bool uncertain = false, allSettled = true;
			unsigned threats = 0;
			vec2 expected = k->m_Vel, expectedPos=k->m_Pos;
			Equivalent same;
			Result hit{};
			Path hitPath;
			for(int i = 0; i < count; ++i)
			{
				const auto scenario = scenarios[i];
				Result v;
				// This cache lives for ONE candidate. Hit runs first. Until a
				// differing input exists the DDNet state is identical by induction.
				// Preserve the original scenario weight and search width.
				if(hit.complete && ((same.fast && scenario==Scenario::FastHit) ||
					(same.late && scenario==Scenario::LateHit) || (same.rush && scenario==Scenario::RushHit)))
				{
					if(ctx.runs>=ctx.limit || Clock::now()>=ctx.deadline)return {};
					++ctx.runs;
					v=hit;
					m_Work=hitPath;
				}
				else
				{
					v=Simulate(source,input,plan,horizon,scenario,ctx,index && !i ? futureTicks : 0,
						scenario==Scenario::Hit?&same:nullptr);
					if(scenario==Scenario::Hit && v.complete){hit=v;hitPath=m_Work;}
				}
				// Simulate checks the deadline before each tick. A complete final
				// rollout is still valid if its last tick used the rest of the budget.
				if(!v.complete) return {};
				// The minimum can never increase after a losing scenario.
				// Return a dominated score, never store a partial path.
				if(index && v.safe < baselineFloor)
				{
					v.discarded = true;
					return v;
				}
				if(index && v.safe == horizon && (holding || tracking || drift) && m_Work.n > 1)
				{
					const float finish = m_Work.points[m_Work.n-1].x;
					float peak = 0;
					bool transfer = false;
					for(int j = 1; j < m_Work.n; ++j)
					{
						transfer |= m_Work.gap[j];
						peak = std::max(peak, std::abs(m_Work.points[j].x-goal));
					}
					if(!transfer)
					{
						const float error = std::abs(finish-goal);
						const float extra = std::max(0.f, peak - g_Config.m_ClAvoidMaxRetreat);
						float penalty = tracking ? 96.f*error :
							holding ? (std::min(error, 64.f)*0.08f + std::min(peak, 64.f)*0.06f +
								std::abs(m_Work.points[1].x-goal)*0.55f)*g_Config.m_ClAvoidHoldStrength : 0.f;
						if(drift) penalty += 18.f*error;
						if(g_Config.m_ClAvoidAntiOvershoot)
						{
							if(tracking) penalty += 180.f*std::max(0.f, (finish-goal)*manual.dir);
							else if(holding) penalty += 0.1f*std::min(extra,64.f)*g_Config.m_ClAvoidHoldStrength;
						}
						deviation = std::max(deviation, (int)std::min(2200.f, penalty));
					}
				}
				threats |= v.reasons;
				allSettled &= v.settled;
				uncertain |= v.uncertain;
				if(!i) { nominal = v.safe; future = v.future; }
				combinedRisk += v.risk;
				passed += v.safe == horizon && !v.reasons;
				total += v.safe;
				// m_Base is committed only after all scenarios complete.
				if(!i && m_Work.n > 1){expected=m_Work.firstVelocity;expectedPos=m_Work.firstPosition;}
				if(i == 0 || v.safe < worst.safe || (v.safe == worst.safe && v.risk > worst.risk))
				{
					worst = v;
					if(!index) critical = scenarios[i];
					m_Worst = m_Work;
				}
			}
			if(index && plan.release==3 && !plan.action.jump && count==1)
			{
				if(m_Sim.m_AvoidAmbiguous || m_Sim.m_AvoidTeleport)worst.discarded=true;
				for(int j=1;j<m_Work.n;++j)if(m_Work.gap[j])worst.discarded=true;
			}
			worst.uncertain |= uncertain;
			worst.settled = allSettled;
			worst.future = future;
			worst.deviation = deviation;
			// Penalize reinforcing the drag after a launch, even if the
			// predicted release makes the nominal stopping point look safe.
			if(ctx.pulls && ctx.impact && neutral && ctx.hammer>=0 && plan.action.dir*pullX>0.f)
				worst.risk+=1500;
			if(count > 1 && worst.safe == horizon && !fullOnly)
				worst.risk += combinedRisk / (4*count);
			worst.nominal = nominal;
			worst.passed = passed;
			worst.totalTicks = total;
			m_Worst.firstVelocity = expected;
			m_Worst.firstPosition = expectedPos;
			if(!index)
			{
				m_Base = m_Worst;
				m_Danger = worst.reasons != 0;
				cause = threats;
				if(m_Danger) tth = worst.safe+1;
				const bool early = ((cause & Fall) && g_Config.m_ClAvoidAntiFall) ||
					((cause & Fly) && g_Config.m_ClAvoidAntiFly) ||
					((cause & Speedup) && g_Config.m_ClAvoidAntiSpeedup);
				const int window = !early ? std::min(react,3) : (ctx.pulls && g_Config.m_ClAvoidAntiPull) ||
					(ctx.impact && g_Config.m_ClAvoidAntiHammer) ? std::max(react, 9) : react;
				const bool overhead = g_Config.m_ClAvoidAntiCeiling && (cause & Fly) && k->m_Vel.y < -0.5f;
				const bool risingHook = g_Config.m_ClAvoidAntiCeilingHook && manual.hook && o.lifting;
				const int bonus = (overhead ? 3 : 0) + (risingHook || o.swing ? 1 + o.releaseBias/15 : 0);
				// Only extend intervention after a simulated contact. Proximity
				// alone cannot override movement or a voluntary hook.
				int leadBrake=0;
				if(!bot && early && g_Config.m_ClAvoidAntiPush && (ctx.impact || ctx.pulls || ctx.nearCount) &&
					(threats & (Pull|Push|Hammer)) && m_Base.n>1)
				{
					const auto travel=m_Base.points[m_Base.n-1]-k->m_Pos;
					const float accel=local->IsGrounded()?k->m_Tuning.m_GroundControlAccel:k->m_Tuning.m_AirControlAccel;
					const float vx=m_Base.firstVelocity.x;
					if(avoid::Retreat(travel.x,travel.y,vx,accel,1+leadTicks))
						leadBrake=std::clamp(int(std::abs(vx)/std::max(.1f,accel)),0,6);
				}
				if(!Enabled(threats) || (tth > window + bonus + leadBrake && !(o.jointLaunch && (cause & Fly)))) worst.reasons = 0;
			}
			return worst;
		};
		auto prepare = [&](avoid::Options &options, Result base) {
			baselineFloor = base.safe;
			emergency = g_Config.m_ClAvoidEmergencyEscape &&
				(base.safe <= 3 + leadTicks/2 || ctx.impact || ctx.pulls > 1);
			options.edge = g_Config.m_ClAvoidPrecisionEdge && !ctx.impact && !ctx.pulls &&
				manual.dir && !manual.jump && !manual.hook && local->IsGrounded() &&
				!(cause & (Pull | Push | Hammer | Speedup)) && options.horizon >= 6;
			// Both uses share the AntiPush switch. A safe manual replay is never
			// overridden except to finish a previously verified held-edge retreat.
			// A jump can enter a ceiling before reaching the adjacent
			// strip, including while a previous edge pulse is latched.
			bool overhead = false;
			if(g_Config.m_ClAvoidAntiPush && (cause & Fly) && (manual.jump || k->m_Vel.y < -0.5f || o.lifting) &&
				(g_Config.m_ClAvoidAntiCeiling || (manual.hook && g_Config.m_ClAvoidAntiCeilingHook)) &&
				(options.pushLatched || lateral(manual.dir,24.f)))
			{
				// The baseline may end at the wall *before* reaching the
				// ceiling. Check the escape column too. This only broadens
				// the search; DDNet still validates every candidate.
				auto *map = source.Collision();
				const int startTile = map->GetPureMapIndex(k->m_Pos);
				for(int j = 1; j <= 4; ++j)
				{
					const int at = startTile - j * map->GetWidth();
					if(at < 0) break;
					const int tile = map->GetTileIndex(at);
					if(tile == TILE_SOLID || tile == TILE_NOHOOK) break;
					if((Tile(tile) | Tile(map->GetFrontTileIndex(at))) & (Freeze | Deep | Live))
					{
						overhead = true;
						break;
					}
				}
			}
			// A nearby wall does not imply steering alone can save a jump.
			// Keep the verified steering pulses first, then permit cancellation.
			options.airBrake = !bot && manual.hook && (cause & Fly) && !local->IsGrounded() &&
				!(k->m_Jumped & 2) && k->m_Vel.y < -(float)k->m_Tuning.m_AirJumpImpulse &&
				g_Config.m_ClAvoidAntiCeiling && options.twice;
			options.ceilingBrake = overhead;
			const bool allowCancel = overhead || options.jointLaunch || options.airBrake;
			if(!allowCancel && options.pushEdge)
				options.steerOnly = manual.jump || manual.hook || !local->IsGrounded();
			if(g_Config.m_ClAvoidAntiPush && options.move && options.brake &&
				(cause & (Freeze | Deep | Live)) && !(cause & (Pull | Hammer | Speedup | Death)) &&
				!ctx.pulls && !options.pushLatched)
			{
				const float travelX = m_Base.n > 1 ? m_Base.points[m_Base.n-1].x-k->m_Pos.x : 0.f;
				if(observedPush && externalX*travelX > 0.f && externalX*k->m_Vel.x > 0.f)
				{
					options.pushDir = externalX > 0.f ? -1 : 1;
					// Leave room for another contact when friction alone
					// would stop us on the very last pixel.
					options.repeat = !manual.dir && lateral(-options.pushDir,5.f) && std::abs(externalX)>2.f;
					options.urgentPush = local->IsGrounded() && base.safe<=1 && std::abs(externalX)>4.f;
					// Prefer a longer verified brake for high incoming speed.
					// Check the shorter pulses too if the long one fails.
					options.hardBrake = options.urgentPush && std::abs(k->m_Vel.x)>5.f;
				}
				else if((cause & Push) && ctx.nearCount && std::abs(k->m_Vel.x)>0.6f &&
					k->m_Vel.x*travelX > 0.f)
					options.pushDir = k->m_Vel.x > 0.f ? -1 : 1;
				// Use the literal adjacent edge rather than a proximity alarm.
				// Wider precision-gap profiles retain their existing behavior.
				if(!(cause & Push) && !ctx.impact && manual.dir && travelX*manual.dir>0.f &&
					g_Config.m_ClAvoidEdgeDistance <= 1 && lateral(manual.dir,local->IsGrounded()?
						4.f + (m_Base.n>1 && k->m_Vel.x*manual.dir>0.f?
							std::clamp((m_Base.points[1].x-k->m_Pos.x)*manual.dir,0.f,4.f):0.f):2.f))
				{
					options.pushDir = -manual.dir;
					options.pushEdge = true;
				}
				// For a manual jump or hook beside a vertical strip, keep
				// the assisted aim, jump edge and hook bit in every rollout.
				if((manual.jump || manual.hook || !local->IsGrounded()) && manual.dir && !ctx.nearCount && !ctx.impact &&
					lateral(travelX>0.f?1:-1,24.f) && std::abs(travelX)>0.1f)
				{
					options.steerOnly = !allowCancel;
					if(!options.pushDir && lateral(manual.dir,6.f))
					{
						options.pushDir = -manual.dir;
						options.pushEdge = true;
						options.pushStop = k->m_Vel.x*manual.dir<=0.f;
					}
				}
			}
			// Prefer a short movement-only retreat from the predicted contact.
			// Keep the full set of scenarios, including the opposite wall.
			if(!bot && !options.pushDir && options.move && options.brake && g_Config.m_ClAvoidAntiPush &&
				(cause & (Pull|Hammer|Push)) && (cause & (Freeze|Deep|Live)) &&
				!(cause & (Death|Speedup)) && m_Base.n>1 && !overhead)
			{
				const vec2 d=m_Base.points[m_Base.n-1]-k->m_Pos;
				const float accel=local->IsGrounded()?k->m_Tuning.m_GroundControlAccel:k->m_Tuning.m_AirControlAccel;
				const int retreat=avoid::Retreat(d.x,d.y,m_Base.firstVelocity.x,accel,1+leadTicks);
				if(retreat && manual.dir!=retreat && lateral(-retreat,32.f))
				{
					options.pushDir=retreat;
					options.hardBrake=base.safe<3;
				}
			}
			// A terrain anchor can overpower counter-steering at a side
			// strip. Permit a release only after the steering pulses fail.
			const float hookX = options.attached ? k->m_HookPos.x-k->m_Pos.x :
				k->m_HookState == HOOK_FLYING ? k->m_HookDir.x : (float)manual.x;
			if(!bot && options.steerOnly && manual.hook && k->HookedPlayer()<0 &&
				options.hook && options.release && m_Base.n > 1 &&
				hookX*(m_Base.points[m_Base.n-1].x-k->m_Pos.x)>0.f)
			{
				options.steerOnly = false;
				options.releaseBrake = true;
			}
			const bool precision = g_Config.m_ClAvoidPrecisionEdge && options.horizon >= 6 &&
				!(cause & (Hammer | Speedup)) && ctx.hammer < 0;
			holding = precision && m_Holding && (ctx.pulls || ctx.impact || (cause & Push)) &&
				g_Config.m_ClAvoidHoldStrength > 0;
			drift = precision && neutral && !ctx.pulls && !ctx.impact && !stationary &&
				g_Config.m_ClAvoidAntiDrift && std::abs(k->m_Vel.x) > 0.6f;
			if(holding) goal = m_HoldX;
			options.hold = holding;
			options.balance = holding && ctx.pulls && k->m_HookState == HOOK_GRABBED &&
				k->HookedPlayer() < 0 && (k->m_Pos.x-goal)*o.counter > 0.5f &&
				k->m_Vel.x*o.counter > 0.f;
			options.drift = drift;
			options.micro = precision && g_Config.m_ClAvoidMicroBrake;
			// A straight wall in the current row supplies an optional target.
			// Collision and the actual movement still come from the full replay.
			if(precision && manual.dir && !ctx.pulls && !ctx.impact && !manual.jump)
			{
				auto *map = source.Collision();
				const int row = map->GetPureMapIndex(k->m_Pos) / map->GetWidth();
				const int col = map->GetPureMapIndex(k->m_Pos) % map->GetWidth();
				for(int j = 1; j <= 5; ++j)
				{
					const int x = col + j*manual.dir;
					if(x < 0 || x >= map->GetWidth()) break;
					const int at = row*map->GetWidth()+x;
					const unsigned tile = Tile(map->GetTileIndex(at)) | Tile(map->GetFrontTileIndex(at));
					if(!(tile & (Freeze | Deep | Live))) continue;
					const float edge = (x + (manual.dir < 0 ? 1 : 0))*32.f;
					const float target = edge - manual.dir*std::max(1, g_Config.m_ClAvoidEdgeDistance);
					goal = k->m_Pos.x + manual.dir*std::max(0.f, (target-k->m_Pos.x)*manual.dir);
					tracking = options.target = true;
					break;
				}
			}
			options.strike = g_Config.m_ClAvoidAntiHammer && ((cause & Hammer) ||
				((ctx.impact || ctx.hammer >= 0) && k->m_Vel.y < -2.f));
			options.combo = combo && options.strike;
			if(options.combo)
			{
				const auto delta = k->m_Pos - source.GetCharacterById(ctx.hammer)->Core()->m_Pos;
				// Prefer counter-steering after a launch. On the ground, brace on
				// the incoming side before the hit. Full replay is still mandatory.
				const int incoming = delta.x > 0.f ? -1 : 1;
				options.exitDir = local->IsGrounded() && !ctx.impact ? incoming :
					std::abs(k->m_Vel.x) > 2.f ? (k->m_Vel.x > 0 ? -1 : 1) : incoming;
				// On descent, avoid landing inside the next contact radius.
				if(k->m_Vel.y > 0.5f)
				{
					options.exitDir = -incoming;
					// When bracketed during landing, retain a viable escape lane
					// instead of steering back into the second hammer.
					if(ctx.secondHammer>=0 && std::abs(k->m_Vel.x)>1.f)
					{
						const float other=k->m_Pos.x-source.GetCharacterById(ctx.secondHammer)->Core()->m_Pos.x;
						if(other*delta.x<0.f)options.exitDir=k->m_Vel.x>0.f?1:-1;
					}
				}
				// Do not accelerate with the pull after a hammer impact.
				// A neutral floor anchor still permits braking in the next frame.
				if(ctx.pulls && ctx.impact && neutral)
					options.exitDir=0;
				options.anchorWeight = 1000;
				options.directionWeight = 250;
			}
			options.bounce = bounce && !options.combo && !ctx.pulls;
			if(g_Config.m_ClAvoidEmergencyEscape && (options.strike || ctx.pulls || o.lifting) && base.safe <= 7)
				emergency = true;
			options.emergency = emergency;
			options.urgentHook = emergency && g_Config.m_ClAvoidEmergencyHook;
			options.hookBrake = g_Config.m_ClAvoidHookBrake && length(k->m_Vel)>3.f && !ctx.pulls &&
				!options.edge && !options.bounce && (options.swing || !local->IsGrounded());
			if(emergency)
			{
				ctx.limit = std::min(maxRuns, ctx.limit + std::max(6, ctx.limit/2));
				ctx.deadline = std::min(std::min(cutoff,charge.Deadline()), start + std::chrono::microseconds(std::min(g_Config.m_ClAvoidBudgetUs, us + 1500)));
			}
			const int free = ctx.limit - ctx.runs;
			const int full = free / count;
			// A rejected rollout may leave enough budget for additional plans.
			options.cap = 1 + full;
			// One short branch is a poor proxy for conflicting attacks. Keep
			// the full beam and the original minimax tie rule when fewer
			// than eight responses fit under concurrent hammer pressure.
			fullOnly = ctx.hammer >= 0 && g_Config.m_ClAvoidAntiHammer && full < 8;
			options.constrained = fullOnly;
			options.pilots = count > 1 && !fullOnly ? std::clamp(free - 4*count, 0, std::min(16, ctx.limit/4)) : 0;
			futureTicks = fullOnly ? 0 : busy ? 5 : emergency ? 10 : o.mode == 2 || o.mode == 4 ? 15 : 6;
			// Reserve a fully verified coast before spending the budget
			// on alternate aims. Never defer contact recovery or a jump
			// that is already being held. A longer lead keeps more room.
			if(!bot && count==1 && !ctx.impact && !observedPush && !ctx.nearCount && !ctx.pulls &&
				!fireChanged && !(input.m_Fire&1) && !manual.dir && !manual.jump && !manual.hook &&
				!local->IsGrounded() && k->m_HookState==HOOK_IDLE && !(k->m_Jumped&3) &&
				k->m_Vel.y>0.f && std::abs(k->m_Vel.x)<1.f && options.jump && options.twice &&
				(cause & Fall) && (cause & (Freeze|Deep|Live)) && !(cause & (Death|Pull|Push|Hammer|Speedup)) &&
				g_Config.m_ClAvoidAntiFall && g_Config.m_ClAvoidPrecisionEdge &&
				options.horizon>=10 && options.cap>=6 && base.safe>1 && base.safe<m_Base.n)
			{
				const int wait=base.safe-1-leadTicks/3;
				const float room=std::max(1,g_Config.m_ClAvoidEdgeDistance);
				if(wait>0 && !m_Base.gap[wait])
				{
					const int at=source.Collision()->GetPureMapIndex(m_Base.points[wait]+vec2(0,room));
					if(!Tile(source.Collision()->GetTileIndex(at)) && !Tile(source.Collision()->GetFrontTileIndex(at)))
					{
						options.coast=wait;
						futureTicks=std::max(futureTicks,10);
					}
				}
			}
			if(options.strike && k->m_HookState == HOOK_GRABBED && k->HookedPlayer() < 0 &&
				k->m_HookPos.y > k->m_Pos.y && !manual.hook && options.hook && options.release)
				options.recast = true;
			// A grabbed ground anchor stays fixed regardless of aim changes.
			// A constrained combo only has room for steering while holding it.
			if(options.combo && options.constrained && options.attached && options.hook && options.aim &&
				k->m_HookPos.y>k->m_Pos.y && !manual.hook && options.cap>1)
			{
				const vec2 dir=normalize(k->m_HookPos-k->m_Pos);
				options.count=1;
				options.anchors[0]={0,0,1,(int)std::lround(400*dir.x),(int)std::lround(400*dir.y)};
			}
			else if(options.cap > 1) Anchors(*local, options, std::min(ctx.deadline, Clock::now() + std::chrono::microseconds(std::min(us/3, g_Config.m_ClAvoidHookBudget))), cause);
			if(options.combo && options.smart && options.count && k->m_HookState == HOOK_IDLE &&
				Clock::now() < ctx.deadline)
			{
				const float side = k->m_Pos.x < source.GetCharacterById(ctx.hammer)->Core()->m_Pos.x ? 1.f : -1.f;
				constexpr float Angle = 25.f * 0.01745329252f;
				const vec2 dir(side*std::sin(Angle), std::cos(Angle));
				const float launch = CCharacterCore::PhysicalSize()*1.5f;
				const float reach = std::clamp((float)k->m_Tuning.m_HookLength, 0.f, 1600.f);
				vec2 hit;
				int tele = 0;
				if(reach > launch && source.Collision()->IntersectLineTeleHook(k->m_Pos+dir*launch,
					k->m_Pos+dir*reach, &hit, nullptr, &tele) == TILE_SOLID)
				{
					options.anchors[0].x = (int)std::lround(dir.x*400);
					options.anchors[0].y = (int)std::lround(dir.y*400);
				}
			}
		};
		auto preview = [&](Plan p) -> Result {
			if(ctx.limit-ctx.runs <= count || Clock::now()-start >= (ctx.deadline-start)*2/3) return {};
			++ctx.previews;
			return Simulate(source, input, p, std::min(o.horizon, std::clamp(baselineFloor+2, 4, 12)), critical, ctx);
		};
		bool deadlineReached = false;
		auto available = [&] {
			if(ctx.limit-ctx.runs < count) return false;
			deadlineReached |= Clock::now() >= ctx.deadline;
			return !deadlineReached;
		};
		auto d = avoid::Search(manual, o, eval, prepare, [&] { m_Selected = m_Worst; }, preview, available);
		d.aborted |= deadlineReached;
		// If time expired AFTER a complete manual replay proved danger,
		// do not issue an irreversible launch just because refinement ran
		// out of time. This fallback never runs on a safe or unknown path.
		const bool interrupted = !bot && d.aborted && !d.index && d.baseline.complete &&
			d.baseline.reasons && manual.hook && !o.manualHookPriority;
		if(interrupted)
		{
			if(o.jointLaunch && o.jump && local->IsGrounded() && (cause & Fly))
				d.choice.action.jump = 0;
			// A held jump cannot fire twice without a release. Unlatch
			// without changing the current impulse to allow an air brake.
			if(manual.jump && o.jump && o.twice && g_Config.m_ClAvoidAntiCeiling &&
				(cause & Fly) && (k->m_Jumped & 3)==1 && !local->IsGrounded() &&
				k->m_Vel.y < -(float)k->m_Tuning.m_AirJumpImpulse)
				d.choice.action.jump = 0;
			if(local->IsGrounded() && !ctx.pulls && ctx.hammer<0 && k->HookedPlayer()<0 &&
				(o.jointLaunch || lateral(manual.dir,24.f)))
			{
				if(o.release && o.hook) d.choice.action.hook = 0;
				if(o.move && o.brake && lateral(manual.dir,24.f))
					d.choice.action.dir = k->m_Vel.x*manual.dir>1.f ? -manual.dir : 0;
			}
			d.index = !avoid::Same(d.choice.action,manual);
		}
		// A partial best effort must not displace a validated combat action.
		if(bot && (!d.index || !d.best.complete || d.best.safe<o.horizon || d.best.reasons ||
			d.best.future>=6000 || !d.baseline.reasons || d.baseline.safe>=o.horizon))
		{
			m_HavePlan = m_ExpectedValid = false;
			// Only team rescues opt in. Keep ordinary combat independent
			// of forecasts from rejected candidates.
			if(observeRescue)
			{
				m_LastId = id;
				m_LastTick = source.GameTick();
				m_Manual = manual;
				m_ExpectedValid = d.baseline.complete && !d.baseline.uncertain &&
					m_Base.n > 1 && !m_Base.gap[1];
				m_Expected = m_ExpectedValid ? m_Base.firstVelocity : k->m_Vel;
				if(m_ExpectedValid) m_ExpectedPos = m_Base.firstPosition;
			}
			m_EdgePushDir = 0;
			return false;
		}
		// A voluntary return only follows an observed release. Never override
		// a rescue, firing input, a new movement request or a nearby player.
		bool returning = false;
		if(allowReturn && m_ReturnUntil >= source.GameTick() && !ctx.pulls && !ctx.nearCount &&
			!ctx.impact && !m_Danger && !d.index && d.baseline.complete && !d.baseline.uncertain &&
			d.baseline.settled && count == 1 && o.horizon >= 8 && local->IsGrounded() &&
			std::abs(k->m_Pos.y-m_HomeY) <= 2.f && m_Base.n > 1)
		{
			const float x = k->m_Pos.x;
			float best = m_Base.points[m_Base.n-1].x;
			if(std::abs(m_HoldX-best) <= 1.f) m_ReturnUntil = -1;
			else if(std::abs(x-m_HoldX) <= 64.f)
			{
				for(int ticks : {1, 2, 3})
				{
					Plan p{manual};
					p.action.dir = m_HoldX > x ? 1 : -1;
					p.turn = ticks;
					Result v = Simulate(source, input, p, o.horizon, Scenario::Hold, ctx);
					if(!v.complete || Clock::now() >= ctx.deadline) break;
					if(v.reasons || !v.settled || v.uncertain || m_Work.n < 2) continue;
					bool level = true;
					for(int j = 1; j < m_Work.n; ++j)
						level &= !m_Work.gap[j] && std::abs(m_Work.points[j].y-m_HomeY) <= 2.f;
					const float stop = m_Work.points[m_Work.n-1].x;
					if(!level || !avoid::ReturnImproves(m_HoldX, x, best, stop)) continue;
					best = stop;
					d.index = 1;
					d.choice = p;
					d.best = v;
					m_Selected = m_Work;
					returning = true;
				}
			}
		}
		// Last-line invariant: never send an incompatible plan, even if a
		// future planner branch bypasses the candidate filters.
		if(o.manualHookPriority && !avoid::KeepsManualHook(d.choice, manual))
		{
			d.choice = {manual};
			d.index = 0;
			d.best = d.baseline;
		}
		// Keep detached characters for the next exact-order copy. Clear()
		// on reset still releases the cache on map changes and disconnect.
		m_Drawing = true;
		m_HavePlan = d.index != 0;
		m_LastId = id;
		m_LastTick = source.GameTick();
		m_Manual = manual;
		m_Plan = d.choice;
		const auto chosen = avoid::At(m_Plan, 0);
		if(d.pushCounter && d.pushEdge)
		{
			if(!m_EdgePushDir) m_EdgePushStart = k->m_Pos.x;
			m_EdgePushDir = manual.dir;
		}
		else m_EdgePushDir = 0;
		bool applied = m_HavePlan && !avoid::Same(chosen, manual);
		if(d.pushCounter && !manual.dir && observedPush && d.choice.turn>=2)
			m_ImpulseDir = chosen.dir;
		m_SteeringOnly = applied && d.pushCounter;
		if(m_SteeringOnly) input.m_Direction = chosen.dir;
		else if(applied) Write(input, chosen);
		const auto &path = m_HavePlan ? m_Selected : m_Base;
		m_ExpectedValid = d.baseline.complete && !interrupted && path.n > 1 && !path.gap[1];
		m_Expected = m_ExpectedValid ? path.firstVelocity : k->m_Vel;
		if(m_ExpectedValid) m_ExpectedPos = path.firstPosition;
		m_Verified = d.best.complete && !d.best.uncertain && d.best.safe == o.horizon && !d.aborted;
		if(interrupted) m_HavePlan = false; // A one-tick fallback is not a replayed plan.
		if(bot) return applied;
		if(d.baseline.complete && !interrupted && !ctx.pulls && ctx.hammer<0 && !o.manualHookPriority && !fireChanged && !(input.m_Fire&1) &&
			Brace(m_Impulses,source,m_Sim,*local,input,o.aim && !manual.hook,ctx.deadline,&path))
		{
			m_Expected=m_Impulses.vel;m_ExpectedPos=m_Impulses.pos;
			m_HavePlan=m_Verified=m_Drawing=false;
			m_SteeringOnly=input.m_Hook==manual.hook && input.m_TargetX==manual.x && input.m_TargetY==manual.y &&
				input.m_Jump==manual.jump;
			applied=true;
		}
		const char *state = emergency ? "Emergency" : applied ? "Avoiding" : m_Danger || d.aborted ? "Predicting" : "Idle";
		char ticks[16] = "-";
		if(tth > 0) std::snprintf(ticks, sizeof(ticks), "%d", tth);
		const char *level = !d.baseline.complete ? "unknown" : tth < 0 ? (m_Verified ? "low" : "uncertain") : tth < 6 ? "high" : "medium";
		std::snprintf(m_Status, sizeof(m_Status), "%s | %s | %s | hit %s / %d ticks%s%s", state, level,
			returning ? "return" : d.pushCounter ? "anti-push" : Reason(cause), ticks, o.horizon, ctx.impact ? " | delta-v" : o.dragging ? " | drag" : "", d.aborted ? " | budget" : "");
		if(g_Config.m_ClAvoidPerformanceHud)Sample(std::chrono::duration<float, std::micro>(Clock::now()-start).count(), frame, ctx.runs, ctx.previews, ctx.tails);
		return applied;
	}

	void Render(IGraphics *g) const
	{
		if(!g_Config.m_ClAvoid || !g_Config.m_ClAvoidDrawPrediction || !m_Drawing) return;
		g->TextureClear();
		g->LinesBegin();
		auto line = [&](vec2 a, vec2 b) {
			IGraphics::CLineItem seg(a.x, a.y, b.x, b.y);
			g->LinesDraw(&seg, 1);
		};
		auto draw = [&](const Path &path, ColorRGBA color, int first=1) {
			g->SetColor(color);
			std::array<IGraphics::CLineItem,50> lines;
			int n=0;
			for(int i=first;i<path.n;++i)
				if(!path.gap[i] && path.points[i-1]!=path.points[i])
					lines[n++]=IGraphics::CLineItem(path.points[i-1],path.points[i]);
			if(n)g->LinesDraw(lines.data(),n);
		};
		const ColorRGBA yellow(1.f, 0.8f, 0.08f, 0.9f), green(0.1f, 1.f, 0.3f, 0.9f);
		// The selected trajectory covers the identical prefix of the
		// base path. Send those segments to the renderer only once.
		int first=1;
		if(m_HavePlan && m_Base.n && m_Selected.n && m_Base.points[0]==m_Selected.points[0])
			while(first<m_Base.n && first<m_Selected.n && m_Base.gap[first]==m_Selected.gap[first] &&
				m_Base.points[first]==m_Selected.points[first])++first;
		draw(m_Base, m_Danger ? ColorRGBA(1.f, 0.12f, 0.15f, 0.9f) : (m_Verified ? green : yellow),first);
		if(m_HavePlan) draw(m_Selected, m_Verified ? green : yellow);
		const auto &path = m_HavePlan ? m_Selected : m_Base;
		if(g_Config.m_ClAvoidHookPrediction && path.n && path.hook)
		{
			g->SetColor(ColorRGBA(0.2f, 0.8f, 1.f, 0.9f));
			line(path.points[0], path.tip);
		}
		g->LinesEnd();
	}
};
