#pragma once
#include <array>
#include <algorithm>
#include <cstdlib>

namespace avoid {
struct Action { int dir, jump, hook, x, y; };
inline bool Same(const Action &a,const Action &b) { return a.dir==b.dir && a.jump==b.jump && a.hook==b.hook && a.x==b.x && a.y==b.y; }
struct Options { int horizon=20, mode=1; bool move=true,jump=true,hook=true,aim=true; };
struct Candidate { Action action; int release=0; }; // 1: release after tick 0; 2: press at tick 1; 3: press/release/press
struct Outcome { int safe=0; bool complete=false; unsigned reasons=0; };
inline int Cost(const Action &a,const Action &b) { return 3*std::abs(a.dir-b.dir)+2*(a.jump!=b.jump)+3*(a.hook!=b.hook)+(a.x!=b.x||a.y!=b.y); }
struct CandidateList { std::array<Candidate, 96> data{}; int size=0;
 void add(Action a,int release=0) { for(int i=0;i<size;i++) if(Same(data[i].action,a)&&data[i].release==release)return; if(size<(int)data.size())data[size++]={a,release}; }
};
inline CandidateList Generate(Action a,Options o) {
 CandidateList l; l.add(a);
 const int dirs[]={a.dir,-1,1,0};
 for(int d:dirs){if(!o.move&&d!=a.dir)continue; Action b=a;b.dir=d;l.add(b);if(o.jump){b.jump=1;l.add(b,1);l.add(b,3);b.jump=0;l.add(b,2);}}
 for(int d:dirs){if(!o.move&&d!=a.dir)continue;Action b=a;b.dir=d;if(o.hook){b.hook=0;l.add(b);if(o.jump){b.jump=1;l.add(b,1);} b=a;b.dir=d;b.hook=1;l.add(b);if(o.jump){b.jump=1;l.add(b,1);}}}
 if(o.hook&&o.aim){constexpr int aims[][2]={{0,-100},{-71,-71},{71,-71},{-100,0},{100,0},{-71,71},{71,71},{0,100}};for(auto &xy:aims){for(int d:dirs){if(!o.move&&d!=a.dir)continue;Action b=a;b.dir=d;b.hook=1;b.x=xy[0];b.y=xy[1];l.add(b);if(o.jump){b.jump=1;l.add(b,1);}}}}
 return l;
}
inline Action At(Candidate c,int tick){if(c.release==1&&tick>0)c.action.jump=0;if(c.release==2&&tick>0)c.action.jump=1;if(c.release==3)c.action.jump=(tick==0||tick==2);return c.action;}
struct Decision { Candidate choice{}; Outcome baseline{},best{}; int index=0, simulations=0; };
// Evaluator must report incomplete when deadline expires. Never use an incomplete candidate.
template<class Eval> Decision Search(Action manual,Options o,Eval eval){
 o.horizon=std::clamp(o.horizon,1,50);o.mode=std::clamp(o.mode,0,2);
 const auto list=Generate(manual,o);Decision r;r.choice=list.data[0];r.baseline=r.best=eval(r.choice,0,o.horizon);r.simulations=1;
 if(!r.baseline.complete||r.baseline.safe>=o.horizon||!r.baseline.reasons)return r;
 const int cap[]={12,28,64};
 // Sample the hook sector early, so a mobile time limit does not always exclude aiming.
 int bestCost=0; for(int k=1;k<list.size&&r.simulations<cap[o.mode];k++){
  int i=k; // interleave early movement variants and late hook-aim variants
  if(list.size>32){i=(k%2)?(k+1)/2:list.size-k/2; if(i>=list.size)continue;}
  const auto c=list.data[i];const auto v=eval(c,i,o.horizon);++r.simulations;if(!v.complete)break;
  int cost=Cost(manual,c.action)+(c.release!=0);
  if(v.safe>r.best.safe||(v.safe==r.best.safe&&r.index!=0&&cost<bestCost)){r.best=v;r.choice=c;r.index=i;bestCost=cost;}
  if(r.best.safe==o.horizon&&o.mode==0)break;
 }
 return r;
}
}
