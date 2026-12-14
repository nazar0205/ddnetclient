#pragma once
#include <cmath>

namespace avoid_hammer
{
struct Aim { int x = 0, y = -1; };

inline Aim Toward(float x, float y)
{
	const float len = std::hypot(x, y);
	if(len < 0.001f) return {};
	return {(int)std::lround(400.f*x/len), (int)std::lround(400.f*y/len)};
}

inline bool Hits(Aim aim, float dx, float dy, float ownRadius, float targetRadius)
{
	const float len = std::hypot((float)aim.x, (float)aim.y);
	if(len == 0.f) return false;
	const float offset = ownRadius*0.75f/len;
	return std::hypot(dx-aim.x*offset, dy-aim.y*offset) < ownRadius*0.5f+targetRadius;
}

inline bool Frozen(int freezeTime, bool deep, bool live)
{
	return freezeTime > 0 || deep || live;
}

// DDNet uses a cyclic counter for fire edges. An automatic pulse adds two
// transitions (press and release), preserving the manual button parity.
struct FireCounter
{
	int offset = 0;
	int LastTick = -1;
	int Wire(int manual, int mask) const { return (manual+offset)&mask; }
	bool Pulse(int tick, int manual, int mask)
	{
		if((manual&1) || tick == LastTick) return false;
		offset = (offset+2)&mask;
		LastTick = tick;
		return true;
	}
};
}
