#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>

// One ledger for all automated inputs evaluated on the same predicted tick.
// Charge CPU intervals, excluding time spent between input callbacks.
class CAiBudget
{
	using Clock=std::chrono::steady_clock;
	int m_Tick=-1,m_Limit=3400,m_Decided=0;
	unsigned m_Slots=0;
	std::array<int,3> m_Used{};
	char m_Line[160]{};
	int Total() const {return m_Used[0]+m_Used[1]+m_Used[2];}
public:
	enum Part { Avoid, Dummy, Hold };
	int Remaining() const {return std::max(0,m_Limit-Total());}
	// Keep a fair share for the remaining connections. Earlier actors
	// can spend less and donate unused time to later ones on this tick.
	int Slice(int tick,float frame,int active,int slot,bool manual)
	{
		Begin(tick,frame);
		const unsigned bit=1u<<std::clamp(slot,0,3);
		// A duplicate callback must leave a share for every unseen slot.
		const int waiting=std::max(1,active-m_Decided+int((m_Slots&bit)!=0));
		if(!(m_Slots&bit)){m_Slots|=bit;++m_Decided;}
		const int reserve=manual && !m_Used[Avoid]?m_Limit/(active+1):0;
		return std::max(1,(Remaining()-reserve)/waiting);
	}
	void Begin(int tick,float frame)
	{
		if(tick==m_Tick)return;
		m_Tick=tick;
		m_Decided=0;m_Slots=0;
		m_Used.fill(0);
		m_Limit=frame>0.019f?2300:frame>0.f && frame<0.011f?2600:3400;
	}
	const char *Line()
	{
		std::snprintf(m_Line,sizeof(m_Line),"AI ms  Avoid %.2f  Dummy %.2f  Hold %.2f  Total %.2f / %.2f%s",
			m_Used[0]/1000.,m_Used[1]/1000.,m_Used[2]/1000.,Total()/1000.,m_Limit/1000.,Remaining()?"":" LIMIT");
		return m_Line;
	}
	class Scope
	{
		CAiBudget *m_pBudget;
		Part m_Part;
		Clock::time_point m_Start=Clock::now();
	public:
		Scope(CAiBudget *budget,Part part,int tick,float frame):m_pBudget(budget),m_Part(part)
		{
			if(budget)budget->Begin(tick,frame);
		}
		Clock::time_point Deadline() const
		{
			if(!m_pBudget)return Clock::time_point::max();
			return m_Start+std::chrono::microseconds(m_pBudget->Remaining());
		}
		~Scope()
		{
			if(m_pBudget)
				m_pBudget->m_Used[m_Part]+=(int)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-m_Start).count();
		}
	};
};
