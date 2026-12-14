#pragma once
#include <algorithm>
#include <cstring>
#include <cmath>

namespace dummy_ai
{
enum Mode { Off=0, Aggressive=1, Guardian=2 };
inline bool AllowedName(const char *list,const char *name)
{
	if(!name || !*name || !list)return false;
	const size_t n=std::strlen(name);
	while(*list)
	{
		while(*list==' ' || *list==',')++list;
		const char *end=list;
		while(*end && *end!=',')++end;
		const char *trim=end;
		while(trim>list && trim[-1]==' ')--trim;
		if((size_t)(trim-list)==n && std::strncmp(list,name,n)==0)return true;
		list=end;
	}
	return false;
}
inline bool Eligible(int mode,int id,int owner,int self,bool allowed,bool frozen)
{
	if(id==self || mode==Off)return false;
	return mode==Guardian ? (id==owner || allowed)&&frozen : id!=owner&&!frozen;
}
inline int FollowDirection(float delta,float vx,float desired)
{
	const float error=std::abs(delta)-desired;
	if(error<24.f && error>-24.f)
		return std::abs(vx)>1.5f?(vx>0?-1:1):0;
	const int toward=delta>=0?1:-1;
	return error>0?toward:-toward;
}
inline int Fire(int counter,bool press,int mask)
{
	counter &= mask;
	if(press && !(counter&1))return (counter+2)&mask;
	return (counter+(counter&1))&mask;
}
}
