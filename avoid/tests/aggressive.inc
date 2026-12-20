// Isolated prediction worlds. The streams depend only on trial and scenario.
// One bot slot per trial. Enemy direct input goes first to stress reaction time.
static void AggressiveLab(int mode, int count, bool multi)
{
#include "defaults.h"
	g_Config.m_ClAvoidMultiThreat=multi;
	const char *names[]={"headOn","lift","thaw","floor","1v2","1v3","1v4"};
	Require(mode>=0 && mode<7 && count>0,"invalid aggressive test");
	int safe=0,secured=0,held=0,freed=0,hits=0,contact=0,all=0,total=0,stalls=0,pulls=0;
	std::vector<double> cost;
	using Clock=std::chrono::steady_clock;
	for(int trial=0;trial<count;++trial)
	{
		unsigned state=0x9e3779b9u*(trial+1)+mode;
		auto sample=[&](int n){state^=state<<13;state^=state>>17;state^=state<<5;return int(state%unsigned(n));};
		const int side=trial%2?1:-1,id=1+(trial+trial/4)%4,n=std::max(1,mode-2);
		AvoidFixture f(16);
		f.hammer=true;
		auto *owner=f.w.GetCharacterById(0);
		auto c=owner->GetCore();
		c.m_Pos=vec2(65,561);
		owner->SetCore(c);owner->m_Pos=c.m_Pos;
		++f.w.m_GameTick;
		f.w.Tick();
		const int x=496+side*(sample(35)-17);
		const int gap=mode==0?83+sample(129):mode==1?92+sample(96):mode==2?32+sample(30):45+sample(94);
		auto *p=f.Spawn(id,x,561,side*(mode==0?5+sample(9):sample(7)-3),0);
		if(mode==0){f.Row(14,TILE_SOLID);f.Row(15,TILE_FREEZE);}
		if(mode==1)
			for(int j=-2;j<=1;++j)f.front[16*f.W+15+side*j].m_Index=TILE_FREEZE;
		if(mode>=2)
		{
			auto *layer=sample(2)?f.tiles:f.front;
			const int edge=mode==2?3+sample(3):6+sample(2);
			for(int j=edge;j<=edge+3;++j)
			{
				layer[17*f.W+15+side*j].m_Index=TILE_FREEZE;
				if(mode>=4)layer[17*f.W+15-side*j].m_Index=TILE_FREEZE;
			}
		}
		CCharacter *q[4]{};
		CNetObj_PlayerInput enemy[4]{};
		int phase[4]{};
		for(int j=0;j<n;++j)
		{
			const int offset=j==0?gap:j==1?-95-sample(65):j==2?120+sample(50):-125-sample(44);
			q[j]=f.Spawn(6+j,x+side*offset,j<2?561:449+sample(49),mode==0?-side*(5+sample(10)):0,0);
			enemy[j]=f.manual;
			phase[j]=sample(8);
		}
		if(mode==2)q[0]->m_FreezeTime=12+sample(116);
		p->m_IsLocal=true;
		f.w.m_AvoidTargetId=f.w.m_LocalClientId=id;
		f.w.m_AvoidStrikeTarget=6;
		CDummyAI ai;
		std::array<bool,MAX_CLIENTS> allies{};
		allies[0]=true;
		auto input=f.manual;
		bool lost=false,thaw=false,hit=false,touch=false,pulled=false,jam=false;
		int idle=0;
		const int horizon=mode==0?60:mode==1?65:90;
		for(int t=0;t<horizon;++t)
		{
			const auto before=Clock::now();
			const int fire=input.m_Fire;
			input=ai.Step(f.w,id,0,dummy_ai::Aggressive,allies,input,0.016f,nullptr,false,850);
			cost.push_back(std::chrono::duration<double,std::micro>(Clock::now()-before).count());
			for(int j=0;j<n;++j)
			{
				auto &in=enemy[j];
				const auto d=p->GetPos()-q[j]->GetPos();
				in.m_TargetX=int(d.x*10);in.m_TargetY=int(d.y*10);
				in.m_Direction=mode==1 || mode==2?0:mode==3?(phase[j]%3)-1:d.x>0?1:-1;
				in.m_Jump=mode==1?t%35==phase[j]:mode==3 && phase[j]%2 && t%30==phase[j];
				in.m_Hook=mode==1?(t%35>=phase[j]+3 && t%35<phase[j]+25):
					(mode>=4 || (mode==0 && phase[j]%2)) && (t+phase[j])%24<19;
				if((mode==0 || mode>=4) && length(d)<63 && (t+phase[j])%3==0)
					in.m_Fire=(in.m_Fire+2)&INPUT_STATE_MASK;
				q[j]->OnDirectInput(&in);
			}
			f.w.m_AvoidStrikeConnected=false;
			bool frozen[4]{};
			for(int j=0;j<n;++j)frozen[j]=q[j]->m_FreezeTime>0;
			p->OnDirectInput(&input);
			for(int j=0;j<n;++j)frozen[j]&=!q[j]->m_FreezeTime;
			++f.w.m_GameTick;
			p->OnPredictedInput(&input);
			for(int j=0;j<n;++j)q[j]->OnPredictedInput(&enemy[j]);
			f.w.Tick();
			for(int j=0;j<n;++j)
			{
				thaw|=frozen[j] && !q[j]->m_FreezeTime;
				pulled|=q[j]->Core()->HookedPlayer()==id;
			}
			hit|=f.w.m_AvoidStrikeConnected;
			touch|=hit || p->Core()->HookedPlayer()>=6;
			idle=(!input.m_Direction && !input.m_Jump && !input.m_Hook && fire==input.m_Fire &&
				length(p->Core()->m_Vel)<.25f && !q[0]->m_FreezeTime)?idle+1:0;
			jam|=idle>=15;
			if(std::getenv("TRACE4") && trial==std::atoi(std::getenv("TRACE4")))
				std::printf("%d p%.0f,%.0f q%.0f,%.0f d%d j%d h%d f%d attached%d timer%d %s\n",t,p->GetPos().x,p->GetPos().y,q[0]->GetPos().x,q[0]->GetPos().y,input.m_Direction,input.m_Jump,input.m_Hook,input.m_Fire,p->Core()->HookedPlayer(),q[0]->m_FreezeTime,ai.Status());
			lost=p->m_FreezeTime || p->GameLayerClipped(p->GetPos());
			if(lost)break;
		}
		int caught=0;
		for(int j=0;j<n;++j)caught+=q[j]->m_FreezeTime>0;
		safe+=!lost;freed+=thaw;hits+=hit;contact+=touch;stalls+=jam;pulls+=pulled;
		if(!lost)
		{
			total+=caught;all+=caught==n;secured+=caught>0;
			if(mode==3 && q[0]->IsGrounded() && RemainsFrozen(f,*p,*q[0],input))++held;
		}
	}
	std::sort(cost.begin(),cost.end());
	double sum=0;
	for(auto x:cost)sum+=x;
	std::printf("AGG4 %s multi=%d n=%d safe=%d secured=%d all=%d total=%d floor180=%d freed=%d primaryHit=%d contact=%d idle=%d pulled=%d mean=%.2f p95=%.2f\n",
		names[mode],multi,count,safe,secured,all,total,held,freed,hits,contact,stalls,pulls,sum/cost.size(),cost[cost.size()*95/100]);
}
