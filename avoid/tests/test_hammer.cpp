#include "hammer_logic.h"
#include <cassert>
#include <iostream>

int main()
{
	using namespace avoid_hammer;
	for(int i=0; i<360; ++i)
	{
		const float angle=i*3.14159265358979323846f/180.f;
		const float x=std::cos(angle), y=std::sin(angle);
		assert(Hits(Toward(62*x,62*y),62*x,62*y,28,28));
		assert(!Hits(Toward(64*x,64*y),64*x,64*y,28,28));
		const auto center=Center(Toward(x,y),28);
		assert(Protected(center,40*x,40*y,42));
		assert(!Protected(center,-62*x,-62*y,42));
	}
	Aim alternate{};
	auto safe=[](Aim a){return Hits(a,57,0,28,28) && !Protected(Center(a,28),42,-35,42);};
	assert(!safe(Toward(57,0)));
	assert(SideSwing(57,0,safe,alternate) && safe(alternate));
	assert(!SideSwing(50,0,[](Aim a){return Hits(a,50,0,28,28) &&
		!Protected(Center(a,28),44,0,42);},alternate));
	assert(Hits(Toward(0,0),0,0,28,28));
	assert(Frozen(10,false,false) && Frozen(-1,false,false) && Frozen(0,true,false) && Frozen(0,false,true));
	assert(!Frozen(0,false,false));
	for(int start=0; start<64; ++start)
	{
		FireCounter c;
		int fire=start;
		if(start&1) { assert(!c.Pulse(10,fire,63)); fire=(fire+1)&63; }
		const int before=fire;
		assert(c.Pulse(10,fire,63) && fire==((before+2)&63));
		assert(!c.Pulse(10,fire,63));
		const int after=fire;
		c.Reset();
		assert(fire==after); // a lifecycle reset never rewinds the wire counter
		assert(c.Pulse(10,fire,63) && fire==((after+2)&63));
		for(int i=11;i<100;++i)
		{
			const int previous=fire;
			assert(c.Pulse(i,fire,63));
			assert(((fire-previous)&63)==2);
		}
		fire=(fire+1)&63; // manual press
		assert(!c.Pulse(100,fire,63));
		fire=(fire+1)&63; // manual release
		assert(c.Pulse(101,fire,63));
	}
	std::cout << "PASS 360 hammer geometry, strict frozen overlap, wrap and lifecycle reset\n";
}
