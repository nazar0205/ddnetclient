#pragma once
#include <cmath>

namespace avoid_hammer
{
struct Aim { int x = 0, y = -1; };
struct Point { float x, y; };
inline float Squared(float x, float y) { return x*x+y*y; }

inline Aim Toward(float x, float y)
{
	const float len2 = Squared(x,y);
	if(len2 < 0.000001f) return {};
	const float scale = 400.f/std::sqrt(len2);
	return {(int)std::lround(x*scale), (int)std::lround(y*scale)};
}

inline Point Center(Aim aim, float ownRadius)
{
	const float len2 = Squared((float)aim.x,(float)aim.y);
	if(len2 == 0.f) return {0.f,0.f};
	const float scale=ownRadius*0.75f/std::sqrt(len2);
	return {aim.x*scale,aim.y*scale};
}

inline bool InCircle(Point center, float dx, float dy, float radius)
{
	return Squared(dx-center.x,dy-center.y) < radius*radius;
}

inline bool Hits(Aim aim, float dx, float dy, float ownRadius, float targetRadius)
{
	if(!aim.x && !aim.y) return false;
	return InCircle(Center(aim,ownRadius),dx,dy,ownRadius*0.5f+targetRadius);
}

inline bool Frozen(int freezeTime, bool deep, bool live)
{
	return freezeTime != 0 || deep || live;
}

// Conservative overlap test: skip the entire swing if a known frozen
// character is within the hit circle (plus a small rounding margin).
inline bool Protected(Point center, float dx, float dy, float radius)
{
	return InCircle(center,dx,dy,radius+0.25f);
}

// One shared cyclic fire counter in CControls, not an independent offset.
// A press/release advances it by two and leaves manual button parity intact.
struct FireCounter
{
	int LastTick = -1;
	bool Ready(int tick, int fire) const { return !(fire&1) && tick != LastTick; }
	void Reset() { LastTick = -1; }
	bool Pulse(int tick, int &fire, int mask)
	{
		if(!Ready(tick,fire)) return false;
		fire = (fire+2)&mask;
		LastTick = tick;
		return true;
	}
};
}
