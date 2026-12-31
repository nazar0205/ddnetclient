#pragma once
#include <algorithm>
#include <cmath>

namespace hook_aim
{
constexpr float Pi=3.14159265358979323846f;
struct Point { float x=0,y=0; };
inline Point operator+(Point a,Point b){return {a.x+b.x,a.y+b.y};}
inline Point operator-(Point a,Point b){return {a.x-b.x,a.y-b.y};}
inline Point operator*(Point a,float s){return {a.x*s,a.y*s};}
inline float Dot(Point a,Point b){return a.x*b.x+a.y*b.y;}
inline float Len2(Point a){return Dot(a,a);}
inline Point Unit(Point a){const float d=std::sqrt(Len2(a));return d>0.0001f?a*(1.f/d):Point{0,-1};}
inline float CosHalf(int fov){return std::cos(std::clamp(fov,1,360)*Pi/360.f);}
inline bool InFov(Point manual,Point aim,int fov){return fov>=360 || Dot(Unit(manual),Unit(aim))>=CosHalf(fov)-1e-6f;}
inline Point Wire(Point dir){dir=Unit(dir);return {(float)std::lround(dir.x*1000.f),(float)std::lround(dir.y*1000.f)};}
// Offset the ray within the hook hit circle. Leave margin for
// direction quantization and movement between two physics samples.
inline Point Flank(Point dir,float distance,float radius,int sign)
{
	const float s=std::min(.45f,.72f*radius/std::max(1.f,distance));
	const Point normal{-dir.y,dir.x};
	return Wire(dir*std::sqrt(1.f-s*s)+normal*(s*sign));
}
inline float SegmentDistance2(Point a,Point b,Point p)
{
	const Point d=b-a;
	const float n=Len2(d);
	const float t=n>0?std::clamp(Dot(p-a,d)/n,0.f,1.f):0.f;
	return Len2(p-(a+d*t));
}
inline bool Hit(Point a,Point b,Point p,float r){return SegmentDistance2(a,b,p)<r*r;}
// Match the core's saturated acceleration: retain excess velocity when
// the input pushes in its existing direction rather than clipping it.
inline float Accelerate(float v,float accel,float maxSpeed,int direction,float friction)
{
	if(direction>0) return v>=maxSpeed?v:std::min(v+accel,maxSpeed);
	if(direction<0) return v<=-maxSpeed?v:std::max(v-accel,-maxSpeed);
	return v*friction;
}
}
