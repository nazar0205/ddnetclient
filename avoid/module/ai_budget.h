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
	int m_Tick=-1,m_Limit=3400;
	bool m_Urgent=false,m_Checked=false,m_Enabled=false;
	std::array<int,3> m_Used{};
	char m_Line[160]{};
	int Total() const {return m_Used[0]+m_Used[1]+m_Used[2];}
public:
	enum Part { Avoid, Dummy, Hold };
	int Remaining() const {return std::max(0,m_Limit-Total());}
	void PrioritizeAvoid(){m_Urgent=true;}
	bool Urgent()const{return m_Urgent;}
	// Reserve the main character's share if the background connection runs first.
	int Available(Part part) const
	{
		if(part==Avoid)return Remaining();
		if(m_Urgent)return part==Hold?0:std::min(Remaining(),400);
		if(m_Enabled && !m_Checked)return std::max(0,Remaining()-m_Limit*2/3);
		return Remaining();
	}
	void Begin(int tick,float frame,bool enabled=false)
	{
		if(tick==m_Tick){m_Enabled|=enabled;return;}
		m_Enabled=enabled;
		m_Checked=m_Urgent=false;
		m_Tick=tick;
		m_Used.fill(0);
		m_Limit=frame>0.019f?2300:frame>0.f && frame<0.011f?2600:3400;
	}
	const char *Line()
	{
		std::snprintf(m_Line,sizeof(m_Line),"AI ms  Avoid %.2f  Dummy %.2f  Hold %.2f  Total %.2f / %.2f%s",
			m_Used[0]/1000.,m_Used[1]/1000.,m_Used[2]/1000.,Total()/1000.,m_Limit/1000.,m_Urgent?" PRIORITY":Remaining()?"":" LIMIT");
		return m_Line;
	}
	class Scope
	{
		CAiBudget *m_pBudget;
		Part m_Part;
		Clock::time_point m_Start=Clock::now();
	public:
		Scope(CAiBudget *budget,Part part,int tick,float frame,bool enabled=false):m_pBudget(budget),m_Part(part)
		{
			if(budget)budget->Begin(tick,frame,enabled);
		}
		Clock::time_point Deadline() const
		{
			if(!m_pBudget)return Clock::time_point::max();
			return m_Start+std::chrono::microseconds(m_pBudget->Available(m_Part));
		}
		~Scope()
		{
			if(m_pBudget && m_Part==Avoid)m_pBudget->m_Checked=true;
			if(m_pBudget)
				m_pBudget->m_Used[m_Part]+=(int)std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-m_Start).count();
		}
	};
};
