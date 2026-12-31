#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace avoid {
// Discrete stopping distance after the next steering input. Treat
// the readout as a search hint, never a contact or a safety certificate.
inline float BrakeRoom(float closing,float decel,int latency)
{
	if(closing<=0.f)return 0.f;
	decel=std::max(.1f,decel);
	const float steps=std::max(0.f,std::ceil(closing/decel)-1.f);
	return closing*std::clamp(latency,0,10)+steps*(closing-.5f*decel*(steps+1.f));
}
inline int Retreat(float dx,float dy,float vx,float decel,int latency)
{
	const float reach=std::abs(dx);
	if(reach<1.f || reach<.5f*std::abs(dy))return 0;
	const float closing=dx>0?vx:-vx;
	const float margin=std::min(96.f,16.f+BrakeRoom(closing,decel,latency));
	return reach<=margin?(dx>0?-1:1):0;
}
struct Action { int dir, jump, hook, x, y; };
inline bool Same(Action a, Action b)
{
	return a.dir == b.dir && a.jump == b.jump && a.hook == b.hook && a.x == b.x && a.y == b.y;
}

// Touch aiming must not invalidate steering when the aim is unused.
inline bool Compatible(Action a, Action b)
{
	return a.dir == b.dir && a.jump == b.jump && a.hook == b.hook &&
		(!a.hook || (a.x == b.x && a.y == b.y));
}
// A prefix, a second steering phase, and independently timed jump/hook edges.
struct Candidate
{
	Action action{};
	int release = 0; // 1 pulse, 2 release/press, 3 double pulse
	int turn = 51, direction = 0, second = 2, drop = 51, refire = 51;
	int aimX = 0, aimY = 0;
	int settle = 51, finalDir = 0, detach = 51;
	int third = 51, thirdX = 0, thirdY = 0;
};
inline Action At(const Candidate &p, int t)
{
	Action a = p.action;
	if(p.turn < 51 && t >= p.turn) a.dir = p.direction;
	if(p.settle < 51 && t >= p.settle) a.dir = p.finalDir;
	if(p.release == 1) a.jump = t == 0;
	if(p.release == 2) a.jump = t == 1;
	if(p.release == 3) a.jump = (t == 0 && p.action.jump) || t == p.second;
	if(p.drop < 51 && t >= p.drop) a.hook = 0;
	if(p.refire < 51 && t >= p.refire)
	{
		a.hook = 1;
		a.x = p.aimX;
		a.y = p.aimY;
	}
	if(p.detach < 51 && t >= p.detach) a.hook = 0;
	if(p.third < 51 && t >= p.third)
	{
		a.hook = 1;
		a.x = p.thirdX;
		a.y = p.thirdY;
	}
	return a;
}
// Only an existing attachment to another player activates priority.
// Ground anchors, flying hooks and released buttons use normal planning.
inline bool PlayerHookPriority(bool enabled, int manualHook, bool grabbed, int hookedPlayer, int localId)
{
	return enabled && manualHook && grabbed && hookedPlayer >= 0 && hookedPlayer != localId;
}
// A protected manual hook must never be released, re-fired or re-aimed by
// the planner, even after the first tick of a multi-stage candidate.
inline bool KeepsManualHook(const Candidate &p, Action manual)
{
	return !manual.hook || (p.action.hook == manual.hook &&
		p.action.x == manual.x && p.action.y == manual.y &&
		p.drop == 51 && p.refire == 51 && p.detach == 51 && p.third == 51);
}
inline Candidate Shift(Candidate p)
{
	p.action = At(p, 1);
	if(p.release == 3 && p.second > 1)
	{
		--p.second;
		p.release = p.second == 1 ? 2 : 3;
	}
	else p.release = (p.release==2 || (p.release==3 && p.second==1)) ? 1 : 0;
	auto advance = [](int &t) { if(t < 51 && --t <= 0) t = 51; };
	advance(p.turn);
	advance(p.settle);
	advance(p.drop);
	advance(p.refire);
	advance(p.detach);
	advance(p.third);
	return p;
}
struct Outcome
{
	int safe = 0;
	bool complete = false;
	unsigned reasons = 0;
	int risk = 0;
	bool uncertain = false;
	// In peer trials keep the unmodified-input outcome separate from
	// hypothetical strikes or releases, even when both share a worst case.
	int nominal = 0, passed = 0, totalTicks = 0;
	bool settled = false, discarded = false;
	int deviation = 0;
	int future = 0; // risk beyond the scoring horizon, never extra survival ticks
};
struct Options
{
	int horizon = 20, mode = 1;
	bool move = true, jump = true, hook = true, aim = true;
	bool brake = true, twice = true, smart = true, release = true, momentum = true;
	bool emergency = false, reuse = false;
	bool manualHookPriority = false;
	int counter = 0;
	bool dragging = false, recast = false, constrained = false;
	bool lifting = false, strike = false, edge = false;
	int anchorWeight = 0, directionWeight = 0, exitDir = 0;
	bool combo = false, bounce = false;
	int pushDir = 0;
	bool jointLaunch = false, releaseBrake = false, airBrake = false;
	bool ceilingBrake = false, hardBrake = false, urgentPush = false;
	bool damp = false, repeat = false, steerOnly = false, pushEdge = false, pushLatched = false, pushStop = false;
	bool microCounter = true, opposed = false;
	bool balance = false, micro = false, hold = false, drift = false, target = false;
	int pilots = 0, coast = 0;
	int cap = 0, brakeDir = 0, sensitivity = 50;
	Candidate prior{};
	bool lock = false, attached = false, rehook = true, hookBrake = false, reserve = false;
	bool swing = false, urgentHook = false;
	int stability = 0, releaseBias = 50, rehookBias = 50;
	std::array<Action, 32> anchors{};
	int count = 0;
};
inline int Cost(Action a, Action b)
{
	return 3 * std::abs(a.dir - b.dir) + 4 * (a.jump != b.jump) +
		5 * (a.hook != b.hook) + 2 * (a.x != b.x || a.y != b.y);
}

// Both actions are piecewise constant. Once tick zero matches, only a
// steering, jump or hook edge in either plan can make them differ.
inline bool SameAfterFirstTick(const Candidate &a, const Candidate &b, int horizon)
{
	const auto sameAt = [&](int t) { return t <= 0 || t >= horizon || Same(At(a, t), At(b, t)); };
	const auto sameStage = [&](int t) { return t >= 51 || sameAt(t); };
	const auto sameEdges = [&](const Candidate &p) {
		if(!sameStage(p.turn) || !sameStage(p.settle) || !sameStage(p.drop) ||
			!sameStage(p.refire) || !sameStage(p.detach) || !sameStage(p.third))
			return false;
		if(p.release && !sameAt(1)) return false;
		if(p.release == 2) return sameAt(2);
		if(p.release == 3 && p.second >= 0 && p.second < horizon)
			return sameAt(p.second) && sameAt(p.second + 1);
		return true;
	};
	return sameEdges(a) && sameEdges(b);
}
struct CandidateList
{
	std::array<Candidate, 192> data{};
	int size = 0;
	bool add(Candidate p, int horizon)
	{
		if(size == (int)data.size()) return false;
		const Action first = At(p, 0);
		for(int i = 0; i < size; ++i)
		{
			if(Same(At(data[i], 0), first) && SameAfterFirstTick(data[i], p, horizon))
				return false;
		}
		data[size++] = p;
		return true;
	}
};

inline CandidateList Generate(Action a, const Options &o)
{
	CandidateList list;
	auto add = [&](Candidate p) {
		if(!o.manualHookPriority || KeepsManualHook(p, a)) list.add(p, o.horizon);
	};
	add({a});
	if(o.airBrake && o.jump)
	{
		// With excess upward speed, an air jump caps velocity. A held
		// button must first be released for DDNet to accept a new edge.
		Candidate brake{a};
		brake.action.jump = !a.jump;
		brake.release = a.jump ? 2 : 1;
		add(brake);
	}
	// A delayed jump still launches one tick later. Try true cancellations
	// before short previews consume the remaining simulation budget.
	const bool corner = o.ceilingBrake || o.releaseBrake;
	if(o.jointLaunch || (corner && a.hook && o.release && o.hook))
	{
		auto cancel = [&](int dir) {
			Action b = a;
			b.dir = dir;
			if(o.jump && a.jump)
			{
				b.jump = 0;
				if(o.release && o.hook)
				{
					b.hook = 0;
					add({b});
					b.hook = 1;
				}
				add({b});
			}
			if(o.release && o.hook)
			{
				b.jump = a.jump;
				b.hook = 0;
				add({b});
			}
		};
		// At a corner, dropping lift while still walking into the wall
		// is not a stop. Reserve a direct rollout for a neutral brake.
		if(a.dir && corner && o.move && o.brake)
			cancel(0);
		cancel(a.dir);
		if(o.move && o.brake)
		{
			if(a.dir && !corner) cancel(0);
			if(o.brakeDir && o.brakeDir != a.dir) cancel(o.brakeDir);
		}
	}
	if(o.reuse) add(o.prior);
	// General ceiling protection, after steering-only pulses have
	// failed. A delayed jump still hits a low ceiling.
	if(o.ceilingBrake && o.jump && a.jump && o.move && o.brake)
	{
		Candidate stop{a};
		stop.action.jump = 0;
		stop.action.dir = 0;
		add(stop);
		stop.action.dir = -a.dir;
		stop.turn = 1;
		add(stop);
	}
	if(o.urgentPush && o.pushDir && o.hook && o.aim && !a.hook && !a.jump && o.count)
	{
		int best=-1;
		for(int i=0;i<o.count;++i)
			if(o.anchors[i].y>0 && o.anchors[i].x*o.pushDir>0 &&
				(best<0 || o.anchors[i].x*o.pushDir>o.anchors[best].x*o.pushDir))best=i;
		if(best>=0)
		{
			Candidate brace{o.anchors[best]};
			brace.action.dir=o.pushDir;
			if(o.release)brace.drop=1;
			brace.turn=2;
			add(brace);
		}
	}
	if(o.lock && o.attached && !a.hook && o.hook && !o.combo)
	{
		Candidate keep{a};
		keep.action.hook = 1;
		add(keep);
	}
	if(o.combo && o.hook && o.aim && !a.hook && o.count)
	{
		// Anchor against the launch first. Each lateral direction is replayed
		// separately because the second contact can reverse the first one.
		Candidate brace{o.anchors[0]};
		brace.action.jump = a.jump;
		brace.action.dir = a.dir;
		add(brace);
		if(o.move)
		{
			const int first=o.exitDir>0?1:-1;
			for(int d : {first,-first})
			{
				brace.action.dir = d;
				add(brace);
			}
		}
	}
	if(o.bounce && o.move && o.brake && o.brakeDir)
	{
		Candidate damp{a};
		damp.action.dir = o.brakeDir;
		damp.turn = 1;
		add(damp);
		damp.turn = 2;
		add(damp);
		damp.action.dir = 0;
		damp.turn = 1;
		damp.direction = o.brakeDir;
		damp.settle = 3;
		add(damp);
	}
	if(o.strike && o.move && o.hook && o.aim && !a.hook && o.count && !o.recast)
	{
		// Moving toward a lateral anchor can carry the tee beyond the
		// second attacker's reach before the next swing.
		for(int sign : {-1, 1})
		{
			int best = -1;
			for(int i = 0; i < o.count; ++i)
				if(o.anchors[i].y > 0 && sign*o.anchors[i].x > 0 &&
					(best < 0 || sign*o.anchors[i].x > sign*o.anchors[best].x)) best = i;
			if(best < 0) continue;
			Candidate side{o.anchors[best]};
			side.action.dir = sign;
			side.action.jump = a.jump;
			add(side);
		}
	}
	// Reserve early slots for immediate defenses even with several peer scenarios.
	if(o.release && a.hook && o.lifting)
	{
		Candidate drop{a};
		drop.action.hook = 0;
		add(drop);
		if(o.move && o.counter) { drop.action.dir = o.counter; add(drop); }
		if(o.brake && o.brakeDir) { drop.action.dir = o.brakeDir; add(drop); }
	}
	// Balance excess anchor tension with a short, fully simulated input.
	// Keep the anchor through the pulse, including the peer-release trial.
	if(o.microCounter && o.balance && o.move && o.brake && o.micro && o.hook && o.counter && !a.hook)
	{
		Candidate trim{a};
		trim.action.hook = 1;
		trim.action.dir = -o.counter;
		trim.turn = 1;
		add(trim);
		trim.turn = 2;
		add(trim);
	}
	if(o.move && o.counter)
	{
		Candidate resist{a};
		resist.action.dir = o.counter;
		add(resist);
		if(o.dragging && o.microCounter && o.brake)
		{
			Candidate pulse = resist;
			pulse.turn = 2;
			add(pulse);
		}
		if(o.hook && o.aim && !a.hook && o.count)
		{
			resist.action.hook = 1;
			resist.action.x = o.anchors[0].x;
			resist.action.y = o.anchors[0].y;
			add(resist);
		}
	}
	if(o.hook && o.aim && !a.hook && (o.strike || o.emergency) && o.count)
	{
		Candidate escape{o.anchors[0]};
		escape.action.dir = a.dir;
		escape.action.jump = a.jump;
		add(escape);
		if(o.move)
		{
			for(int dir : {-1, 1}) { escape.action.dir = dir; add(escape); }
		}
	}
	// Re-aiming a grabbed hook has no effect until a release edge.
	if(o.rehook && o.recast && o.aim && o.count)
	{
		Candidate retry{a};
		retry.refire = 1;
		retry.aimX = o.anchors[0].x;
		retry.aimY = o.anchors[0].y;
		add(retry);
	}
	if(o.dragging && o.hook && o.aim && !a.hook && o.count)
	{
		Candidate hold{a};
		hold.action.hook = 1;
		hold.action.x = o.anchors[0].x;
		hold.action.y = o.anchors[0].y;
		add(hold);
		if(o.release) { hold.drop = 3; add(hold); }
	}
	// Keep the initial pull and release candidates before finer steering.
	if(o.opposed && o.move && o.microCounter && o.brake)
	{
		for(int side : {-1, 1})
		{
			Candidate pulse{a};
			pulse.action.dir = side;
			pulse.turn = 1;
			add(pulse);
		}
	}
	if(o.micro && o.brake && o.move && (o.edge || (o.hold && o.microCounter) || o.drift))
	{
		const int direction = o.counter ? o.counter : o.brakeDir;
		if(direction)
		{
			for(int ticks : {1, 2, 3})
			{
				Candidate pulse{a};
				pulse.action.dir = direction;
				pulse.turn = ticks;
				add(pulse);
				if(o.hold && o.hook && o.aim && !a.hook && o.count && o.release)
				{
					pulse.action.hook = 1;
					pulse.action.x = o.anchors[0].x;
					pulse.action.y = o.anchors[0].y;
					pulse.drop = ticks + 1;
					add(pulse);
				}
			}
		}
	}
	// Delay a change of direction only when a fully replayed braking
	// sequence remains viable. Do not spend emergency slots on deferral.
	if(o.edge && o.move)
	{
		Candidate stop{a};
		stop.action.dir = 0;
		add(stop);
	}
	if((!o.emergency || o.edge) && o.move && a.dir && o.horizon >= 6)
	{
		Candidate coast{a};
		coast.turn = 1;
		add(coast);
		if(o.brake && o.brakeDir) { coast.direction = o.brakeDir; add(coast); }
		if(o.edge && o.brake && o.brakeDir)
		{
			coast.settle = 2;
			add(coast);
			coast.settle = 51;
		}
		coast.turn = 2;
		coast.direction = 0;
		add(coast);
		if(o.brake && o.brakeDir) { coast.direction = o.brakeDir; add(coast); }
	}
	Action b = a;
	if(o.brake && o.brakeDir)
	{
		b.dir = o.brakeDir;
		add({b});
		if(o.move)
		{
			Candidate pulse{b};
			pulse.turn = 1;
			add(pulse);
		}
		if(o.jump) { b.jump = 1; add({b, 1}); }
	}
	if(o.release && a.hook) { b = a; b.hook = 0; add({b}); }
	if(o.release && a.hook && o.lifting)
	{
		for(int delay : {1, 2, 3, 4 + (100-o.releaseBias)/25})
		{
			Candidate timed{a};
			timed.drop = delay;
			add(timed);
		}
	}
	auto anchor = [&](int i) {
		if(!o.hook || !o.aim || i >= o.count) return;
		b = a;
		b.hook = 1;
		b.x = o.anchors[i].x;
		b.y = o.anchors[i].y;
		if(a.hook)
		{
			if(!o.release || !o.rehook) return;
			Candidate retry{a};
			retry.action.hook = 0;
			retry.refire = 1 + (100-o.rehookBias)/60;
			retry.aimX = b.x;
			retry.aimY = b.y;
			add(retry);
		}
		else add({b});
	};
	if(o.lock && o.rehook && o.release && o.hook && a.hook && !o.combo && !o.hold)
	{
		// Delay restoring manual hook only while its replay shows danger.
		for(int wait : {3, 5, 8})
		{
			Candidate waitForArc{a};
			waitForArc.action.hook = 0;
			waitForArc.refire = wait;
			waitForArc.aimX = a.x;
			waitForArc.aimY = a.y;
			add(waitForArc);
		}
	}
	if(!o.combo && !o.hold && o.hook && o.aim && o.count)
	{
		if(o.urgentHook) { anchor(0); anchor(1); }
		if(o.hookBrake && !a.hook && o.release && (o.swing || o.brakeDir))
		{
			Candidate pulse{o.anchors[0]};
			pulse.action.dir = a.dir;
			pulse.action.jump = a.jump;
			for(int ticks : {1, 2, 4}) { pulse.drop = ticks; add(pulse); }
		}
		if(o.rehook && o.smart && o.release && o.count > 1 && o.horizon >= 7)
		{
			// Each stage is a real release edge followed by a fresh aim.
			for(int i = 0; i < std::min(2,o.count); ++i)
			{
				Candidate chain{a};
				chain.action.hook = 1;
				if(!a.hook) { chain.action.x=o.anchors[i].x; chain.action.y=o.anchors[i].y; }
				chain.drop = 1 + (100-o.releaseBias)/40;
				chain.refire = chain.drop + 1 + (100-o.rehookBias)/60;
				const Action next = o.anchors[(i+1)%o.count];
				chain.aimX=next.x; chain.aimY=next.y;
				add(chain);
				chain.detach = chain.refire + 2;
				chain.third = chain.detach + 1;
				chain.thirdX=o.anchors[(i+2)%o.count].x;
				chain.thirdY=o.anchors[(i+2)%o.count].y;
				add(chain);
			}
		}
	}
	for(int d : {a.dir, 0, -1, 1})
	{
		if(!o.move && d != a.dir) continue;
		b = a;
		b.dir = d;
		add({b});
		if(o.jump)
		{
			b.jump = 1;
			add({b, 1});
			b.jump = 0;
			add({b, 2});
		}
		if(d == a.dir)
		{
			if(o.hook) { b = a; b.hook = 1; add({b}); }
			anchor(0);
			anchor(1);
		}
	}
	for(int i = 2; i < o.count; i++) anchor(i);
	if(o.jump && o.twice)
	{
		b = a;
		b.jump = 1;
		add({b, 3});
		if(o.horizon > 8)
		{
			Candidate delayed{b, 3};
			delayed.second = std::clamp(o.horizon / 3, 5, 16);
			add(delayed);
		}
	}
	return list;
}

// Evaluate the actual simulated stop rather than extrapolating friction.
inline bool ReadyToStrike(int tick, int delay, int reload, bool pressed, float distance, float reach)
{
	return !pressed && reload <= 0 && tick >= delay && distance <= reach;
}

inline bool ReturnImproves(float home, float current, float idle, float stop)
{
	const float error = std::abs(home-stop);
	return error + 0.5f < std::abs(home-idle) && error < std::abs(home-current) &&
		((home-current)*(home-stop) >= 0 || error <= 1.f);
}

struct Decision
{
	Candidate choice{};
	Outcome baseline{}, best{};
	int index = 0, simulations = 0;
	bool aborted = false;
	bool pushCounter = false, pushEdge = false;
};

// Refine a small beam of complete rollouts. The caller retains the path only
// when a new incumbent wins. Never compare a truncated prefix to a full run.
template<class Eval, class Prepare, class Save, class Probe, class Room>
Decision Search(Action manual, Options o, Eval eval, Prepare prepare, Save save, Probe probe, Room available)
{
	o.horizon = std::clamp(o.horizon, 1, 50);
	Decision r;
	r.choice = {manual};
	r.baseline = r.best = eval(r.choice, 0, o.horizon);
	r.simulations = 1;
	r.aborted = !r.baseline.complete;
	if(r.aborted) return r;
	const bool danger = r.baseline.safe < o.horizon && r.baseline.reasons;
	if(!danger && !o.pushLatched) return r;
	if(danger) prepare(o, r.baseline);
	// An observed shove or held edge input first gets a short steering-only
	// response. Every accepted pulse must survive the existing full replay.
	if(o.pushDir && o.move && o.brake && available())
	{
		const int attempts = !o.urgentPush && !o.pushEdge && manual.dir && manual.dir != o.pushDir ? 6 : 3;
		for(int i = o.pushStop ? (o.damp ? -2 : -1) : 0; i < attempts && available(); ++i)
		{
			Candidate pulse{manual};
			pulse.action.dir = i == -2 ? manual.dir : i == -1 ? 0 : o.pushDir;
			const int phase = o.hardBrake ? 2 - i % 3 : o.repeat ? (i + 1) % 3 : i % 3;
			pulse.turn = i < 0 ? 1 : 1 + phase;
			pulse.direction = o.urgentPush || o.pushEdge || i >= 3 ? 0 : manual.dir;
			if(i>=0 && Same(At(pulse, 0), manual)) continue;
			const Outcome v = eval(pulse, 1, o.horizon);
			++r.simulations;
			if(v.discarded) continue;
			if(!v.complete)
			{
				r.aborted = true;
				break;
			}
			if(v.discarded || v.reasons || v.safe < o.horizon || v.nominal < r.baseline.nominal ||
				v.future >= 6000) continue;
			r.choice = pulse;
			r.best = v;
			r.index = 1;
			r.pushCounter = true;
			r.pushEdge = o.pushEdge;
			save();
			return r;
		}
	}
	if(!danger || r.aborted) return r;
	const int caps[] = {12, 28, 64, 36, 48};
	const int cap = std::clamp(o.cap ? o.cap : caps[std::clamp(o.mode, 0, 4)], 1, 192);
	if(cap == 1 || !available()) return r;
	// Preserve manual descent only if the delayed air jump clears the
	// same complete replay and its tail. A timeout cannot win.
	if(o.coast>0 && o.coast<o.horizon && o.jump && o.twice && !manual.jump && !manual.hook)
	{
		Candidate pulse{manual};
		pulse.release=3;
		pulse.second=o.coast;
		const auto v=eval(pulse,1,o.horizon);
		++r.simulations;
		if(!v.complete){r.aborted=true;return r;}
		if(!v.discarded && !v.reasons && v.safe==o.horizon && v.nominal==o.horizon && v.future<6000)
		{
			r.choice=pulse;r.best=v;r.index=1;
			save();
			return r;
		}
	}
	auto list = Generate(manual, o);
	struct Node { int score = -1000000; Candidate plan{}; };
	std::array<Node, 12> beam{};
	int bestScore = -1000000;
	auto run = [&](int i) {
		const Candidate p = list.data[i];
		if(o.steerOnly)
		{
			auto first = At(p,0);
			first.dir = manual.dir;
			if(!Same(first,manual) || p.release || p.drop<51 || p.refire<51 || p.detach<51 || p.third<51) return;
		}
		if(o.manualHookPriority && !KeepsManualHook(p, manual)) return;
		const Outcome v = eval(p, i, o.horizon);
		++r.simulations;
		if(v.discarded) { if(!o.constrained) --r.simulations; return; }
		if(!v.complete) { r.aborted = true; return; }
		int cost = Cost(manual, p.action) + (p.turn < o.horizon) + (p.settle < o.horizon) + (p.detach < o.horizon) + (p.release != 0) +
			2 * (p.drop < o.horizon) + 2 * (p.refire < o.horizon);
		if(!o.emergency && p.action.jump && !manual.jump) cost += 3;
		if(o.reuse && !o.emergency)
		{
			cost += Cost(p.action, o.prior.action);
			if(o.prior.action.hook != p.action.hook && !o.lifting) cost += 3;
			if(o.prior.action.dir * p.action.dir < 0) cost += 2;
		}
		if(!o.combo && !o.emergency)
		{
			if(o.lock && o.attached && !p.action.hook && !o.lifting && !o.swing) cost += 1+o.stability/10;
			if(o.reserve && !manual.hook && !o.attached && p.action.hook) cost += 3;
			if(o.reuse && p.action.hook && o.prior.action.hook &&
				(p.action.x != o.prior.action.x || p.action.y != o.prior.action.y)) cost += o.stability/10;
			if(p.third < o.horizon) cost += 2;
		}
		const bool survives = v.safe >= o.horizon && !v.reasons;
		// A verified ground stop can remain close to the wall even when
		// margin costs would otherwise reward running back across the map.
		const bool stop = survives && o.edge && v.settled && !p.action.hook &&
			!p.action.jump && !p.release && p.refire >= o.horizon && At(p, o.horizon-1).dir == 0;
		const int preference = stop ? 3000 + (o.target ? 0 : p.action.dir == manual.dir ? 400 : p.action.dir == 0 ? 200 : 0) : 0;
		const int displacement = survives && v.future < 6000 ? std::clamp(v.deviation, 0, 2200) : 0;
		const int futurePenalty = std::clamp(v.future, 0, 9000);
		const int brace = o.combo && p.action.hook && p.action.y > 0 ?
			o.anchorWeight + (p.action.dir == o.exitDir ? o.directionWeight : 0) : 0;
		int flicker = 0;
		if(o.lock && !o.combo && manual.hook && o.stability && survives)
		{
			const bool wasHeld = o.attached;
			if((p.action.hook != 0) != wasHeld) flicker += 3*o.stability;
			if(p.refire < 3) flicker += o.stability;
			if(p.drop < 2) flicker += o.stability;
		}
		const int score = brace - flicker + preference - displacement - futurePenalty + (survives ? 100000 : v.safe * 160 + v.passed * 120 + v.nominal * 4 + v.totalTicks) -
			std::clamp(v.risk, 0, 2000) - cost * (o.emergency ? 1 : 3 + (100 - o.sensitivity) / 10) -
			(v.uncertain ? 75 : 0);
		Node n{score, p};
		for(auto &slot : beam) if(n.score > slot.score) std::swap(n, slot);
		if(score <= bestScore || v.safe < r.baseline.safe) return;
		// Avoid sacrificing an already viable path for a speculative threat.
		// When an unavoidable branch ties the worst time, still save other
		// branches if the observed trajectory is at least as good.
		const auto &base = r.baseline;
		if(!survives && base.nominal == o.horizon && v.nominal < o.horizon) return;
		const bool broader = v.passed > base.passed && v.nominal >= base.nominal && v.totalTicks > base.totalTicks;
		// When every branch has the same earliest impact, accept a measurable
		// recovery in the remaining branches, never at the expense of Hold.
		const bool recovery = (!o.constrained || o.combo) && o.emergency && v.safe == base.safe &&
			v.nominal >= base.nominal && v.passed >= base.passed &&
			v.totalTicks >= base.totalTicks + 3 && v.future <= base.future;
		if(!survives && !broader && !recovery && v.safe <= base.safe + (o.emergency ? 0 : 1)) return;
		bestScore = score;
		r.index = i;
		r.choice = p;
		r.best = v;
		save();
	};
	const int original = list.size;
	const bool wide = cap >= 12 && (o.emergency || o.mode == 2 || o.mode == 4);
	const int seed = std::min(list.size, std::max(5, wide ? cap / 2 : cap * 2 / 3));
	auto room = [&]() { return !r.aborted && available() && r.simulations < cap; };
	// Always try immediate responses before spending time on short previews.
	const int direct = std::min(seed, 4);
	for(int i = 1; i < direct && room(); ++i) run(i);
	// A fully replayed cancellation or settled stop at a corner
	// needs no beam refinement in the absence of external pressure.
	const bool cornerStop = (o.releaseBrake || o.ceilingBrake) && !r.choice.action.dir;
	if((o.jointLaunch || o.releaseBrake) && !o.combo && !o.strike && !o.dragging && r.index &&
		r.best.safe == o.horizon && !r.best.reasons && !r.best.uncertain &&
		r.best.future < 6000 && (r.choice.action.dir == manual.dir || (cornerStop && r.best.settled)))
		return r;
	if(room() && o.pilots && original > direct)
	{
		std::array<int, 192> rank{};
		for(int i = direct; i < original && i < direct + o.pilots && room(); ++i)
		{
			const auto p = list.data[i];
			const Outcome preview = probe(p);
			if(!preview.complete) break;
			const int value = preview.safe*128 - std::min(120, preview.risk) - Cost(manual, p.action);
			int j = i;
			while(j > direct && rank[j-1] < value)
			{
				rank[j] = rank[j-1];
				list.data[j] = list.data[j-1];
				--j;
			}
			rank[j] = value;
			list.data[j] = p;
		}
	}
	for(int i = direct; i < seed && room(); ++i) run(i);
	auto expand = [&](Candidate p) {
		if(o.manualHookPriority && !KeepsManualHook(p, manual)) return;
		if(room() && list.add(p, o.horizon)) run(list.size - 1);
	};
	for(int round = 0; round < (wide ? 6 : o.emergency ? 3 : 2) && room(); ++round)
	{
		const auto parents = beam;
		const int split = std::clamp((r.baseline.safe + 1) / (round + 2), 1, 12);
		const int width = wide ? 12 : 4;
		const int stopAt = wide ? r.simulations + std::max(4, (cap - r.simulations) / (6-round)) : cap;
		for(int j = 0; j < width && r.simulations < stopAt; ++j)
		{
			const Node &node = parents[j];
			if(!room() || node.score == -1000000) break;
			Candidate p = node.plan;
			// Late rounds explore timings relative to the predicted impact.
			if(wide && round >= 3)
			{
				const int edge = std::clamp(r.baseline.safe - round + 3, 1, o.horizon);
				if(o.move)
				{
					p.turn = edge;
					p.direction = o.brake && o.brakeDir ? o.brakeDir : -p.action.dir;
					p.settle = edge + 1;
					p.finalDir = 0;
					expand(p);
				}
				p = node.plan;
				if(p.action.hook && o.release)
				{
					p.drop = edge;
					p.third = p.refire = p.detach = 51;
					expand(p);
				}
				p = node.plan;
			}
			if(o.move)
			{
				if(p.turn < o.horizon-1 && p.settle == 51)
				{
					p.settle = std::min(o.horizon-1, p.turn + 1 + round);
					p.finalDir = p.direction ? 0 : -p.action.dir;
					expand(p);
					p = node.plan;
				}
				p.settle = 51;
				p.turn = split;
				p.direction = round == 0 ? 0 : (p.action.dir ? -p.action.dir : o.brakeDir);
				expand(p);
			}
			p = node.plan;
			if(o.jump && o.twice)
			{
				p.release = 3;
				p.action.jump = 1;
				p.second = std::max(2, split + 1);
				expand(p);
			}
			p = node.plan;
			if(p.action.hook && o.release)
			{
				if(p.refire < o.horizon-1 && p.third == 51)
				{
					p.detach = std::min(o.horizon-1, p.refire + 1 + round);
					expand(p);
				}
				p.third = p.detach = p.refire = 51;
				p.drop = split;
				expand(p);
				if(o.rehook && o.smart && o.aim && o.hook && o.count)
				{
					p.refire = split + 1 + (100-o.rehookBias)/60;
					const auto aim = o.anchors[(round + 1) % o.count];
					p.aimX = aim.x;
					p.aimY = aim.y;
					expand(p);
				}
			}
			p = node.plan;
			if(o.hook && !p.action.hook)
			{
				p.action.hook = 1;
				if(o.aim && o.count)
				{
					auto aim = o.anchors[round % o.count];
					p.action.x = aim.x;
					p.action.y = aim.y;
				}
				expand(p);
			}
			if(o.jump) { p.action.jump = 1; p.release = 1; expand(p); }
		}
	}
	for(int i = seed; i < original && room(); ++i)
	{
		// Expansions have already been evaluated.
		run(i);
	}
	return r;
}
template<class Eval>
Decision Search(Action a, Options o, Eval eval)
{
	return Search(a, o, eval, [](Options &, Outcome) {}, [] {}, [](Candidate) { return Outcome{}; }, [] { return true; });
}
}
