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
	}
	assert(Hits(Toward(0,0),0,0,28,28));
	assert(Frozen(10,false,false) && Frozen(0,true,false) && Frozen(0,false,true));
	assert(!Frozen(0,false,false));
	FireCounter c;
	assert(c.Pulse(10,0,63) && c.Wire(0,63)==2);
	assert(!c.Pulse(10,0,63));
	assert(c.Wire(1,63)==3);
	assert(!c.Pulse(11,1,63));
	assert(c.Wire(2,63)==4);
	assert(c.Pulse(12,2,63) && c.Wire(2,63)==6);
	for(int i=13;i<100;++i) {
		const int before=c.Wire(2,63);
		assert(c.Pulse(i,2,63));
		assert(((c.Wire(2,63)-before)&63)==2);
	}
	std::cout << "PASS hammer geometry 360 degrees, frozen filter and fire counter\n";
}
