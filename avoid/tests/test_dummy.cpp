#include "dummy_logic.h"
#include <cassert>
#include <iostream>
int main()
{
	using namespace dummy_ai;
	assert(AllowedName("Alice, Bob,Player One","Bob"));
	assert(AllowedName("Alice, Bob,Player One","Player One"));
	assert(!AllowedName("Alice, Bob","Bo"));
	assert(!AllowedName("","Alice"));
	assert(!Eligible(Guardian,2,0,1,false,true));
	assert(Eligible(Guardian,2,0,1,true,true));
	assert(Eligible(Guardian,0,0,1,false,true));
	assert(!Eligible(Guardian,0,0,1,false,false));
	assert(!Eligible(Aggressive,0,0,1,true,false));
	assert(Eligible(Aggressive,2,0,1,false,false));
	assert(!Eligible(Aggressive,2,0,1,false,true));
	assert(FollowDirection(500,0,300)==1);
	assert(FollowDirection(100,0,300)==-1);
	assert(FollowDirection(300,0,300)==0);
	assert(FollowDirection(-500,0,300)==-1);
	for(int i=0;i<64;++i)
	{
		assert(!(Fire(i,true,63)&1));
		assert(!(Fire(i,false,63)&1));
		assert(Fire(i,false,63)==((i+(i&1))&63));
	}
	std::cout<<"PASS dummy whitelist, modes, distance control and fire counter\n";
}
