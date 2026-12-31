#include "hook_aim_logic.h"
#include <cassert>
#include <iostream>
int main()
{
	using namespace hook_aim;
	for(int a=0;a<360;++a)
	{
		const float angle=a*Pi/180.f;
		const Point d={std::cos(angle),std::sin(angle)};
		assert(InFov({1,0},d,360));
		assert(InFov(d,Wire(d),1));
		for(int side:{-1,1})
		{
			const auto flank=Unit(Flank(d,240.f,30.f,side));
			assert(Hit(flank*42.f,flank*300.f,d*240.f,30.f));
			assert(!InFov(d,flank,5));
			assert(side*(d.x*flank.y-d.y*flank.x)>0.f);
		}
		assert(Hit({0,0},d*100.f,d*50.f,30.f));
		assert(!Hit({0,0},d*100.f,d*150.f,30.f));
	}
	assert(InFov({1,0},{1,0.5f},60));
	assert(!InFov({1,0},{1,1},60));
	assert(!InFov({1,0},{-1,0},359));
	assert(Accelerate(12,2,10,1,0.9f)==12);
	assert(Accelerate(0,2,10,-1,0.9f)==-2);
	assert(Accelerate(9,2,10,1,0.9f)==10);
	assert(Accelerate(-12,2,10,-1,0.9f)==-12);
	assert(Accelerate(10,2,10,0,0.5f)==5);
	assert(Hit({42,0},{122,0},{105,29},30));
	assert(!Hit({42,0},{122,0},{105,31},30));
	std::cout<<"PASS hook aim FOV, quantization, segment collision and movement\n";
}
