// Fixed input streams for both binaries. Count contact only on an actual
// hook attachment or hammer hit. A rescue requires 15 consecutive free ticks.
static void AwarenessLab()
{
#include "defaults.h"
	using Clock=std::chrono::steady_clock;
	const char *names[]={"divide","bridge","ledge","pitRescue","rearPull","crossPull","escort","roof","abyss","contested","pinchRescue","chasm","liftPull"};
	const int seed=std::getenv("PASS")?std::atoi(std::getenv("PASS")):1;
	for(int mode=0;mode<13;++mode)
	{
		int lost=0,contact=0,secured=0,pulled=0;
		std::vector<double> cost;
		for(int trial=0;trial<16;++trial)
		{
			AvoidFixture f(16);
			f.hammer=true;
			const int side=trial%2?1:-1,id=1+(trial+trial/4)%4,k=trial/2;
			const bool pit=mode==3 || mode==9 || mode==12;
			const bool rescue=pit || mode==6 || mode==10;
			const bool chasm=mode==8 || mode==11;
			const int shift=(seed*11+k*7)%17;
			const int center=496;
			const int start=chasm?-158+shift:mode<3?-235+shift:pit?-154+shift:70+shift+k*5;
			const int goal=chasm?306:mode<3?220+shift:pit?0:start+65+shift;
			auto *owner=f.w.GetCharacterById(0);
			auto core=owner->GetCore();
			core.m_Pos=vec2(rescue?center+side*goal:center-side*410,561);
			owner->SetCore(core);
			owner->m_Pos=core.m_Pos;
			// Commit relocation before drawing hazards. A teleport from the
			// fixture spawn must not sweep the owner through a new strip.
			++f.w.m_GameTick;
			f.w.Tick();
			if(rescue)owner->m_FreezeTime=145;
			if(chasm)
			{
				f.tuning[0].m_HookLength=250;
				for(int j=-3;j<=6;++j)
				{
					f.tiles[18*f.W+15+side*j].m_Index=0;
					f.front[19*f.W+15+side*j].m_Index=TILE_FREEZE;
				}
				f.Row(mode==11?16:14,TILE_NOHOOK);
			}
			else if(mode==0 || mode==1 || pit)
			{
				for(int j=-2;j<=2;++j)
				{
					if(mode==0)f.Column(15+j,TILE_FREEZE);
					else if(mode==1)
					{
						f.tiles[18*f.W+15+side*j].m_Index=0;
						f.front[19*f.W+15+side*j].m_Index=TILE_FREEZE;
					}
					else f.tiles[17*f.W+15+j].m_Index=TILE_FREEZE;
				}
				if(mode==1)f.Row(9+k%3,TILE_SOLID);
			}
			else if(mode==2)
			{
				for(int y=15-k%3;y<=17;++y)f.tiles[y*f.W+15].m_Index=TILE_FREEZE;
				f.Row(7,TILE_SOLID);
			}
			else
			{
				f.Column(15,TILE_FREEZE);
				if(mode==7){f.Row(14,TILE_SOLID);f.Row(15,TILE_FREEZE);}
			}
			auto *p=f.Spawn(id,center+side*start,561,side*(chasm?6+k:mode<3?5+k:-k),0);
			auto *q=rescue?owner:f.Spawn(6,center+side*goal,561,0,0);
			auto *r=mode==12?f.Spawn(7,center+side*110,435,0,0):mode==9?f.Spawn(7,center+side*144,561,0,0):mode>=4 && !chasm?f.Spawn(7,center-side*(112+shift),561,0,0):nullptr;
			auto *s=mode==5 || mode==10?f.Spawn(8,center-side*(168+shift),515,0,0):nullptr;
			f.w.m_AvoidTargetId=f.w.m_LocalClientId=id;
			f.w.m_AvoidStrikeTarget=q->GetCid();
			p->m_IsLocal=true;
			CDummyAI ai;
			std::array<bool,MAX_CLIENTS> allies{};
			allies[0]=true;
			auto input=f.manual,enemy=f.manual,rear=f.manual,extra=f.manual;
			int streak=0;
			bool touch=false,grab=false;
			for(int t=0;t<90;++t)
			{
				const auto before=Clock::now();
				input=ai.Step(f.w,id,0,rescue?dummy_ai::Guardian:dummy_ai::Aggressive,allies,input,0.016f,nullptr,false,850);
				cost.push_back(std::chrono::duration<double,std::micro>(Clock::now()-before).count());
				auto aim=[&](CCharacter *actor,CNetObj_PlayerInput &in,int phase){
					if(!actor)return;
					const auto d=p->GetPos()-actor->GetPos();
					in.m_TargetX=int(d.x*10);in.m_TargetY=int(d.y*10);
					in.m_Hook=(t+phase)%27<21;
					actor->OnDirectInput(&in);
				};
				if(mode>=4 && !chasm && !rescue)
				{
					enemy.m_Direction=-side;
					enemy.m_TargetX=-side*200;
					if(t%9==k)enemy.m_Fire=(enemy.m_Fire+2)&INPUT_STATE_MASK;
					q->OnDirectInput(&enemy);
				}
				aim(r,rear,k);aim(s,extra,k+8);
				f.w.m_AvoidStrikeConnected=false;
				p->OnDirectInput(&input);
				++f.w.m_GameTick;
				p->OnPredictedInput(&input);
				if(mode>=4 && !chasm && !rescue)q->OnPredictedInput(&enemy);
				if(r)r->OnPredictedInput(&rear);
				if(s)s->OnPredictedInput(&extra);
				f.w.Tick();
				grab|=(r && r->Core()->HookedPlayer()==id) || (s && s->Core()->HookedPlayer()==id);
				touch|=p->Core()->HookedPlayer()==q->GetCid() || f.w.m_AvoidStrikeConnected;
				if(std::getenv("TRACE_AWARE") && trial==std::atoi(std::getenv("TRACE_AWARE")))
					std::printf("TRACE %s %d x%.0f y%.0f v%.1f d%d j%d h%d q%.0f pull%d %s\n",names[mode],t,p->GetPos().x,p->GetPos().y,p->Core()->m_Vel.x,input.m_Direction,input.m_Jump,input.m_Hook,q->GetPos().x,r?r->Core()->HookedPlayer():-1,ai.Status());
				if(p->m_FreezeTime || p->Core()->m_DeepFrozen || p->Core()->m_LiveFrozen || p->GameLayerClipped(p->GetPos()))
				{
					++lost;
					break;
				}
				streak=touch && !q->m_FreezeTime?streak+1:0;
				if(rescue && streak>=15)break;
			}
			contact+=touch;pulled+=grab;
			secured+=!p->m_FreezeTime && !p->GameLayerClipped(p->GetPos()) && (rescue?streak>=15:q->m_FreezeTime>0);
		}
		std::sort(cost.begin(),cost.end());
		double sum=0;
		for(auto us:cost)sum+=us;
		std::printf("AWARE %s n=16 safe=%d contact=%d secured=%d pulled=%d ticks=%zu mean=%.2f p95=%.2f\n",
			names[mode],16-lost,contact,secured,pulled,cost.size(),sum/cost.size(),cost[cost.size()*95/100]);
	}
}
