#pragma once
#include "avoid_search.h"
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <game/client/prediction/gameworld.h>
#include <game/client/prediction/entities/character.h>
#include <game/collision.h>
#include <game/mapitems.h>
#include <chrono>
#include <cmath>

class CAvoid
{
 enum { Freeze=1, Death=2, Pull=4, Push=8, Fall=16, Fly=32, Hammer=64 };
 struct CPath { std::array<vec2,51> a{}; int n=0; };
 CPath m_Red{},m_Green{};
 bool m_RedDanger=false,m_GreenSafe=false;
 CGameWorld m_Sim;
 using Clock=std::chrono::steady_clock;
 static avoid::Action Action(const CNetObj_PlayerInput &i){return {i.m_Direction,i.m_Jump,i.m_Hook,i.m_TargetX,i.m_TargetY};}
 static void Apply(CNetObj_PlayerInput &i,avoid::Action a){i.m_Direction=a.dir;i.m_Jump=a.jump;i.m_Hook=a.hook;i.m_TargetX=a.x;i.m_TargetY=a.y; if(!a.x&&!a.y)i.m_TargetY=-1;}
 static bool Incoming(CGameWorld &w,int id){for(int j=0;j<MAX_CLIENTS;j++)if(j!=id)if(auto *p=w.GetCharacterById(j))if(p->Core()->HookedPlayer()==id)return true;return false;}
 static bool DeadTile(CCharacter &c){auto *p=c.Collision();const vec2 v=c.Core()->m_Pos;float r=c.GetProximityRadius()/3.f;
  for(float x:{-r,r})for(float y:{-r,r})if(p->GetCollisionAt(v.x+x,v.y+y)==TILE_DEATH||p->GetFrontCollisionAt(v.x+x,v.y+y)==TILE_DEATH)return true;
  return c.GameLayerClipped(v);
 }
 static unsigned Danger(CCharacter &c){if(DeadTile(c))return Death;const auto *p=c.Core();return (c.m_FreezeTime>0||p->m_DeepFrozen||p->m_LiveFrozen||p->m_IsInFreeze)?Freeze:0;}
 static bool Enabled(unsigned reason){if(reason&Death)return g_Config.m_ClAvoidAntiDeath;return ((reason&Pull)&&g_Config.m_ClAvoidAntiPull)||((reason&Push)&&g_Config.m_ClAvoidAntiPush)||((reason&Hammer)&&g_Config.m_ClAvoidAntiHammer)||((reason&Fall)&&g_Config.m_ClAvoidAntiFall)||((reason&Fly)&&g_Config.m_ClAvoidAntiFly);}
 public:
 void Reset(){m_Red.n=m_Green.n=0;m_RedDanger=m_GreenSafe=false;m_Sim.Clear();}
 bool Override(CGameWorld &source,int id,CNetObj_PlayerInput &input){
  m_Red.n=m_Green.n=0;m_RedDanger=m_GreenSafe=false;
  if(!g_Config.m_ClAvoid)return false;
  auto *local=source.GetCharacterById(id);if(!local||!source.Collision()||Danger(*local))return false;
  const auto manual=Action(input);avoid::Options opts{g_Config.m_ClAvoidPrediction,g_Config.m_ClAvoidMode,!!g_Config.m_ClAvoidAutoMove,!!g_Config.m_ClAvoidAutoJump,!!g_Config.m_ClAvoidAutoHook,!!g_Config.m_ClAvoidAutoAim};
  // Do not redirect manual weapon fire while automatically aiming a hook.
  if(input.m_Fire&1)opts.aim=false;
  const int ms[]={2,4,7};const auto deadline=Clock::now()+std::chrono::milliseconds(ms[std::clamp(opts.mode,0,2)]);
  std::array<CPath,96> paths{};
  auto evaluate=[&](avoid::Candidate cand,int index,int horizon)->avoid::Outcome{
   if(Clock::now()>=deadline)return {};
   m_Sim.CopyWorldAvoid(&source);
   m_Sim.m_LocalClientId=id;
   m_Sim.m_WorldConfig.m_PredictEvents=false;
   m_Sim.m_WorldConfig.m_PredictTiles=true;
   m_Sim.m_WorldConfig.m_PredictDDRace=true;
   m_Sim.m_WorldConfig.m_PredictFreeze=1;
   auto *p=m_Sim.GetCharacterById(id);if(!p)return {};
   p->m_CanMoveInFreeze=false;
   auto &path=paths[index];path.a[0]=p->Core()->m_Pos;path.n=1;
   bool pull=Incoming(m_Sim,id),push=false,hammer=false,fall=false,fly=false;
   for(int t=0;t<horizon;t++){
    if(Clock::now()>=deadline)return {t,false,0};
    const vec2 oldVel=p->Core()->m_Vel;
    CNetObj_PlayerInput in=input;Apply(in,avoid::At(cand,t));
    m_Sim.m_AvoidTargetId=id;m_Sim.m_AvoidHammerHit=false;
    p->OnDirectInput(&in);++m_Sim.m_GameTick;p->OnPredictedInput(&in);m_Sim.Tick();
    p=m_Sim.GetCharacterById(id);if(!p)return {t,true,Death};
    const vec2 v=p->Core()->m_Vel;path.a[path.n++]=p->Core()->m_Pos;
    pull|=Incoming(m_Sim,id);hammer|=m_Sim.m_AvoidHammerHit;
    fall|=v.y>0.5f;fly|=std::abs(v.x)>0.5f||v.y< -0.5f;
    // Nearby collision/force classification is heuristic; actual velocity is DDNet physics.
    for(int j=0;j<MAX_CLIENTS;j++)if(j!=id)if(auto *other=m_Sim.GetCharacterById(j))if(distance(other->Core()->m_Pos,p->Core()->m_Pos)<p->GetProximityRadius()*2.f&&distance(oldVel,v)>0.2f)push=true;
    unsigned danger=Danger(*p);
    if(danger){danger|=(pull?Pull:0)|(push?Push:0)|(hammer?Hammer:0)|(fall?Fall:0)|(fly?Fly:0);if(!(danger&(Pull|Push|Hammer|Fall|Fly)))danger|=Fly;return {t,true,danger};}
   }
   return {horizon,true,0};
  };
  const auto decision=avoid::Search(manual,opts,[&](avoid::Candidate c,int i,int h){auto v=evaluate(c,i,h);if(i==0&&v.complete&&!Enabled(v.reasons))v.reasons=0;return v;});
  m_Red=paths[0];m_RedDanger=decision.baseline.complete&&decision.baseline.reasons!=0;
  m_Green=paths[decision.index];m_GreenSafe=decision.best.complete&&decision.best.safe>=opts.horizon;
  m_Sim.Clear();
  if(!decision.index)return false;Apply(input,decision.choice.action);return true;
 }
 void Render(IGraphics *pGraphics){if(!g_Config.m_ClAvoid||!g_Config.m_ClAvoidDrawPrediction)return;
  auto draw=[&](const CPath &path,float r,float g){if(path.n<2)return;pGraphics->TextureClear();pGraphics->LinesBegin();pGraphics->SetColor(ColorRGBA(r,g,0.12f,0.85f));for(int i=1;i<path.n;i++){IGraphics::CLineItem line(path.a[i-1].x,path.a[i-1].y,path.a[i].x,path.a[i].y);pGraphics->LinesDraw(&line,1);}pGraphics->LinesEnd();};
  if(m_RedDanger)draw(m_Red,1.f,0.f);if(m_GreenSafe)draw(m_Green,0.f,1.f);
 }
};
