#include "avoid_search.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace avoid;

// Compare insertion/rejection and first-winner order against dense replay.
static void CheckTimelineDedup()
{
 std::mt19937 rng(0x49);
 const auto pick = [&](int n) { return static_cast<int>(rng() % n); };
 const auto edge = [&] { return pick(3) ? 51 : pick(51); };
 for(int horizon=1; horizon<=50; ++horizon){
  CandidateList actual;
  std::array<Candidate, 192> reference{};
  int count=0;
  for(int i=0; i<384; ++i){
   Candidate p{{0,1,1,20,-30}};
   p.turn=edge(); p.direction=pick(3)-1;
   p.settle=edge(); p.finalDir=pick(3)-1;
   p.release=pick(4); p.second=edge();
   p.drop=edge(); p.refire=edge(); p.detach=edge(); p.third=edge();
   p.aimX=40; p.aimY=-pick(2)*30;
   p.thirdX=60; p.thirdY=pick(2)*60;
   if(i % 11 == 0) p=reference[pick(std::max(1,count))];
   if(i % 29 == 0) ++p.action.x;
   bool duplicate=false;
   for(int j=0; j<count && !duplicate; ++j){
    int tick=0;
    while(tick<horizon && Same(At(reference[j],tick),At(p,tick))) ++tick;
    duplicate=tick==horizon;
   }
   const bool insert=!duplicate && count<static_cast<int>(reference.size());
   assert(actual.add(p,horizon)==insert);
   if(insert) reference[count++]=p;
   assert(actual.size==count);
  }
  for(int j=0; j<count; ++j){
   for(int t=0; t<horizon; ++t)
    assert(Same(At(actual.data[j],t),At(reference[j],t)));
  }
 }
 Candidate stop{{1,0,0,20,-30}}, late=stop;
 late.turn=49;
 CandidateList lastTick;
 assert(lastTick.add(stop,49) && !lastTick.add(late,49));
 assert(lastTick.add(late,50)); // tick 49 is now inside the horizon
 late.turn=51;
 assert(!lastTick.add(late,50));
 // Even with a released hook, exact aim coordinates are part of the input.
 ++late.action.x;
 assert(lastTick.add(late,50));
 std::cout<<"PASS candidate dedup matches tick replay at all 50 horizons\n";
}

int main(){
 for(int speed=0;speed<=40;++speed)for(int a=1;a<=8;++a){
  const float decel=.5f*a;
  float exact=0;
  for(float v=speed-decel;v>0;v-=decel)exact+=v;
  assert(BrakeRoom(speed,decel,0)==exact);
  for(int side:{-1,1}){
   assert(Retreat(side*10,0,side*speed,decel,1)==-side);
   assert(Retreat(side*30,0,-side*speed,decel,1)==0);
   assert(!Retreat(0,side*10,speed,decel,2));
  }
 }
 assert(!Retreat(44,0,4,2,1) && Retreat(44,0,12,2,1)==-1);
 std::cout<<"PASS discrete stopping distance and directional margins\n";
 CheckTimelineDedup();
 {
  const Action a{1,0,0,100,0};
  Options push; push.horizon=16; push.pushDir=-1;
  auto evaluate=[](Candidate p,int index,int horizon){
   return index && p.action.dir==-1 ? Outcome{horizon,true,0} : Outcome{2,true,1};
  };
  auto decision=Search(a,push,evaluate);
  assert(decision.pushCounter && At(decision.choice,0).dir==-1 &&
    At(decision.choice,1).dir==a.dir && At(decision.choice,0).hook==a.hook);
  push.pushEdge=true;
  decision=Search(a,push,evaluate);
  assert(decision.pushCounter && decision.pushEdge && At(decision.choice,1).dir==0);
  push.pushLatched=true; push.pushStop=true;
  decision=Search(a,push,[](Candidate,int,int horizon){return Outcome{horizon,true,0};});
  assert(decision.pushCounter && At(decision.choice,0).dir==0);
  push.pushLatched=false; push.pushStop=false;
  decision=Search(a,push,[](Candidate,int,int horizon){return Outcome{horizon,true,0};});
  assert(!decision.index && !decision.pushCounter);
  push.move=false; push.brake=false;
  decision=Search(a,push,evaluate);
  assert(!decision.pushCounter);
  push.move=true; push.brake=true; push.pushEdge=true;
  const Action armed{1,1,1,123,-321};
  decision=Search(armed,push,evaluate);
  assert(decision.pushCounter && At(decision.choice,0).dir==-1 &&
    At(decision.choice,0).jump==armed.jump && At(decision.choice,0).hook==armed.hook &&
    At(decision.choice,0).x==armed.x && At(decision.choice,0).y==armed.y);
  assert(At(decision.choice,1).jump==armed.jump && At(decision.choice,1).hook==armed.hook);
  push.pushEdge=false;
  push.urgentPush=push.hardBrake=true;
  decision=Search(a,push,evaluate);
  assert(decision.pushCounter && decision.choice.turn==3 && decision.simulations==2);
  decision=Search(a,push,[](Candidate p,int index,int horizon){
   return index && p.turn==1 ? Outcome{horizon,true,0} : Outcome{1,true,1};
  });
  assert(decision.pushCounter && decision.choice.turn==1 && decision.simulations==4);
  push.steerOnly=true;
  decision=Search(armed,push,[](Candidate p,int,int horizon){
   return !p.action.jump ? Outcome{horizon,true,0} : Outcome{1,true,1};
  });
  assert(!decision.pushCounter && At(decision.choice,0).jump);
  std::cout<<"PASS unified Anti-Push pulse, return, latch, safe input, manual actions and disabled steering\n";
 }
 {
  const Action launch{0,1,1,0,-300};
  Options opts;
  opts.jointLaunch=true;
  opts.cap=4;
  for(const int mask : {0,1,2}) {
   auto selected=Search(launch,opts,[&](Candidate p,int,int horizon) {
    for(int t=0;t<horizon;++t) {
     const Action step=At(p,t);
     if((step.jump | (step.hook<<1))!=mask) return Outcome{t,true,1};
    }
    return Outcome{horizon,true,0};
   });
   assert(selected.index && selected.best.safe==opts.horizon && selected.simulations<=opts.cap);
  }
  opts.manualHookPriority=true;
  auto list=Generate(launch,opts);
  for(int i=0;i<list.size;++i) assert(KeepsManualHook(list.data[i],launch));
  std::cout<<"PASS joint launch cancellation, independent inputs and protected hook\n";
 }
 const Action manual{1,0,0,100,0}; Options o{20,2,true,true,true,true};
 o.anchors[0]={0,0,1,0,-200};o.count=1;
 auto d=Search(manual,o,[](Candidate,int,int h){return Outcome{h,true,0};});assert(d.index==0&&d.simulations==1);std::cout<<"PASS safe manual input is untouched\n";
 d=Search(manual,o,[](Candidate c,int,int h){return c.action.dir==-1?Outcome{h,true,0}:Outcome{3,true,1};});assert(d.choice.action.dir==-1&&d.best.safe==20);std::cout<<"PASS selects safer counter-movement\n";
 d=Search(manual,o,[](Candidate c,int,int h){return c.action.hook&&c.action.y<0?Outcome{h,true,0}:Outcome{1,true,1};});assert(d.choice.action.hook&&d.choice.action.y<0);std::cout<<"PASS selects alternate hook direction\n";
 d=Search(manual,o,[](Candidate c,int,int h){return At(c,0).jump==0&&At(c,1).jump==1?Outcome{h,true,0}:Outcome{2,true,1};});assert(d.choice.release==2);std::cout<<"PASS release/press jump sequence\n";
 d=Search(manual,o,[](Candidate,int i,int){return i?Outcome{19,false,0}:Outcome{2,true,1};});assert(d.index==0&&d.simulations==2);std::cout<<"PASS incomplete simulation rejected\n";
 bool timeForAnother=true;
 int deadlineCalls=0,deadlineSaves=0;
 d=Search(manual,o,[&](Candidate,int i,int h){
  ++deadlineCalls;
  if(!i)return Outcome{2,true,1};
  timeForAnother=false; // this full simulation completed at the cutoff
  return Outcome{h,true,0};
 },[](Options &,Outcome){},[&]{++deadlineSaves;},
 [](Candidate){return Outcome{};},[&]{return timeForAnother;});
 assert(d.index && d.best.complete && deadlineCalls==2 && deadlineSaves==1);
 std::cout<<"PASS cutoff keeps a completed plan without starting another replay\n";
 d=Search(manual,o,[](Candidate,int,int){return Outcome{2,true,0};});assert(d.index==0&&d.simulations==1);std::cout<<"PASS disabled hazard ignored\n";
 Options off{20,2,false,false,false,false};assert(Generate(manual,off).size==1);std::cout<<"PASS feature toggles preserve manual input\n";
 d=Search(manual,o,[](Candidate,int,int){return Outcome{2,true,1};});assert(d.index==0&&d.simulations<=64);std::cout<<"PASS no benefit means no override, simulation cap respected\n";
 for(int mode=0;mode<3;mode++){o.mode=mode;d=Search(manual,o,[](Candidate,int,int){return Outcome{0,true,1};});assert(d.simulations<=(mode==0?12:mode==1?28:64));}
 std::cout<<"PASS all mode budgets\n";
 o.horizon=500;d=Search(manual,o,[](Candidate,int,int h){assert(h==50);return Outcome{h,true,0};});assert(d.index==0);std::cout<<"PASS horizon clamp\n";
 Candidate twice{{1,1,0,100,0},3};assert(At(twice,0).jump&& !At(twice,1).jump&&At(twice,2).jump&&!At(twice,3).jump);std::cout<<"PASS double jump input sequence\n";

 Options mixed{};
 mixed.mode=2; mixed.cap=64; mixed.brakeDir=-1;
 mixed.anchors[0]={0,0,1,0,-200};mixed.count=1;
 d=Search(manual,mixed,[](Candidate c,int,int h){
  if(At(c,0).dir==-1 && At(c,3).dir==0)return Outcome{h,true,0};
  return Outcome{At(c,0).dir==-1?5:3,true,1};
 });
 assert(d.index && d.best.safe==20 && d.choice.turn<=3);
 std::cout<<"PASS beam refines steering after braking\n";
 d=Search(manual,mixed,[](Candidate c,int,int h){
  if(c.action.dir==-1)return Outcome{h,true,0,300};
  if(c.action.dir==0)return Outcome{h,true,0,5};
  return Outcome{1,true,1};
 });
 assert(d.index && !d.choice.action.dir);
 std::cout<<"PASS terminal risk and minimal intervention\n";
 Candidate sequence{{-1,1,1,0,-300},3,4,0,5,3,6,150,-150};
 for(int t=1;t<=9;++t){
   assert(Same(At(sequence,t),At(Shift(sequence),t-1)));
 }
 Candidate remaining=sequence;
 for(int t=0;t<10;++t){assert(Same(At(sequence,t),At(remaining,0)));remaining=Shift(remaining);}
 std::cout<<"PASS rolling double jump and rehook timings\n";
 mixed.cap=1;
 d=Search(manual,mixed,[](Candidate,int,int){return Outcome{1,true,1};});
 assert(!d.index && d.simulations==1);
 std::cout<<"PASS hard one-run budget\n";

 mixed.cap=16;
 d=Search(manual,mixed,[](Candidate c,int,int h){
  if(c.action.dir==-1)return Outcome{3,true,1,0,true,h,1,h+3};
  return Outcome{3,true,1,0,true,5,0,8};
 });
 assert(d.index && d.best.safe==3 && d.best.passed==1);
 std::cout<<"PASS improve other scenarios on tied worst case\n";
 d=Search(manual,mixed,[](Candidate c,int,int h){
  if(c.action.dir==-1)return Outcome{8,true,1,0,true,8,1,h+8};
  return Outcome{3,true,1,0,true,h,1,h+3};
 });
 assert(!d.index);
 std::cout<<"PASS preserve viable observed path against speculative risk\n";
 Options edge{};
 edge.cap=3;
 edge.brakeDir=-1;
 d=Search(manual,edge,[](Candidate p,int,int h){
  return At(p,0).dir==1 && At(p,1).dir==0 ? Outcome{h,true,0} : Outcome{3,true,1};
 });
 assert(d.index && d.choice.turn==1 && Same(d.choice.action,manual));
 std::cout<<"PASS one more verified manual tick before stop\n";
 edge.lifting=true;
 edge.emergency=true;
 edge.cap=2;
 d=Search({0,0,1,0,-200},edge,[](Candidate p,int,int h){
  return !p.action.hook ? Outcome{h,true,0} : Outcome{1,true,1};
 });
 assert(d.index && !d.choice.action.hook);
 std::cout<<"PASS ceiling release with two trials\n";
 edge.counter=-1;
 d=Search({0,0,0,200,0},edge,[](Candidate p,int,int h){
  return p.action.dir==-1 ? Outcome{h,true,0} : Outcome{1,true,1};
 });
 assert(d.index && d.choice.action.dir==-1);
 std::cout<<"PASS pull defense before lateral drift\n";
 edge={};
 edge.edge=true;
 edge.emergency=true;
 edge.cap=4;
 d=Search(manual,edge,[](Candidate p,int,int h){
  if(At(p,h-1).dir==1)return Outcome{3,true,1};
  Outcome v{h,true,0,p.action.dir==1 ? 180 : 0};
  v.settled=true;
  return v;
 });
 assert(d.index && d.choice.turn==1 && Same(d.choice.action,manual));
 std::cout<<"PASS prefer verified ground stop to retreat near edge\n";
 Candidate multi{{1,0,1,1,-1}};
 multi.turn=2; multi.direction=-1; multi.settle=4;
 multi.drop=2; multi.refire=4; multi.detach=6; multi.aimY=100;
 auto shifted=multi;
 for(int i=0;i<80;i++){
  assert(Same(At(multi,i),At(shifted,0)));
  shifted=Shift(shifted);
  assert(shifted.turn==51 || i==0);
 }
 assert(!At(multi,6).hook && At(multi,4).hook && !At(multi,4).dir);
 std::cout<<"PASS rolling settle and second release, inactive timers stay inactive\n";
 assert(Compatible(manual,{1,0,0,100,3}));
 assert(!Compatible({1,0,1,100,0},{1,0,1,100,3}));
 std::cout<<"PASS touch jitter preserves unused aim only\n";
 Options drag{};
 drag.counter=-1; drag.dragging=true; drag.cap=4;
 d=Search({0,0,0,0,-100},drag,[](Candidate p,int,int h){
  return p.action.dir==-1 && !At(p,2).dir ? Outcome{h,true,0} : Outcome{1,true,1};
 });
 assert(d.index && d.best.safe==20);
 std::cout<<"PASS counter pulse against sustained drag\n";
 d=Search(manual,drag,[](Candidate,int i,int h){
  Outcome v{i?h:1,true,i?0u:1u};v.discarded=i!=0;return v;
 });
 assert(!d.index && !d.aborted);
 std::cout<<"PASS pruned candidates cannot be applied\n";
 Options stages{};
 stages.cap=12; stages.pilots=6; stages.emergency=true;
 int previews=0, saves=0;
 d=Search(manual,stages,[](Candidate,int i,int h){
  return i ? Outcome{h,false,0} : Outcome{1,true,1};
 },[](Options &,Outcome){},[&]{++saves;},[&](Candidate){++previews;return Outcome{6,true,0};},[]{return true;});
 assert(d.aborted && !d.index && !saves && !previews);
 d=Search(manual,stages,[](Candidate,int,int){return Outcome{2,true,1};},
  [](Options &,Outcome){},[&]{++saves;},[&](Candidate){++previews;return Outcome{6,true,0};},[]{return true;});
 assert(previews>0 && !saves && !d.index);
 std::cout<<"PASS previews cannot win without completed replays\n";
 stages.cap=40;
 d=Search(manual,stages,[](Candidate p,int i,int h){
  if(!i)return Outcome{4,true,1};
  Outcome v{h,true,0};v.future=p.action.dir==-1?0:6000;return v;
 });
 assert(d.index && d.choice.action.dir==-1);
 std::cout<<"PASS delayed collision penalized without extending survival count\n";
 d=Search(manual,stages,[](Candidate p,int,int h){
  return p.action.dir==-1 ? Outcome{2,true,1,0,true,h,1,h+10} : Outcome{2,true,1,0,true,h,1,h+5};
 });
 assert(d.index && d.choice.action.dir==-1);
 std::cout<<"PASS emergency improves remaining branches on worst-case tie\n";
 for(int horizon=1;horizon<=50;horizon++)
 for(int cap : {1,2,4,8,12,16,24,32,40,48,64,96,128,160,192}){
  stages.cap=cap; stages.horizon=horizon;
  int calls=0;
  d=Search(manual,stages,[&](Candidate,int,int){++calls;return Outcome{0,true,1};});
  assert(calls<=cap && !d.index);
 }
 std::cout<<"PASS 750 horizon and plan budget combinations\n";
 Options precision{};
 precision.hold=precision.micro=true; precision.counter=-1; precision.cap=12;
 d=Search({0,0,0,0,100},precision,[](Candidate p,int i,int h){
  if(!i)return Outcome{3,true,1};
  Outcome v{h,true,0};v.deviation=p.action.dir==-1 && p.turn==1?0:900;return v;
 });
 assert(d.index && d.choice.action.dir==-1 && !At(d.choice,1).dir);
 std::cout<<"PASS position hold selects a verified one-tick correction\n";
 d=Search(manual,precision,[](Candidate p,int,int h){
  if(p.action.dir!=-1)return Outcome{2,true,1};
  Outcome v{h,true,0};v.deviation=2200;return v;
 });
 assert(d.index && d.best.safe==20);
 std::cout<<"PASS forced retreat takes priority over position hold\n";
 assert(ReturnImproves(100,80,81,95));
 assert(!ReturnImproves(100,80,99,95));
 assert(!ReturnImproves(100,80,82,105));
 assert(ReturnImproves(100,120,119,101));
 std::cout<<"PASS return improves idle stop and avoids overshoot in both directions\n";
 Options opposing{};
 opposing.opposed=true;
 auto sides=Generate({0,0,0,200,0},opposing);
 bool left=false,right=false;
 for(int i=0;i<sides.size;i++){
  auto p=sides.data[i];
  if(p.turn==1 && !p.direction){left|=p.action.dir<0;right|=p.action.dir>0;}
 }
 assert(left && right);
 std::cout<<"PASS competing pulls have both short steering responses\n";
 assert(ReadyToStrike(5,4,0,false,60.f,63.f));
 assert(!ReadyToStrike(5,4,1,false,60.f,63.f));
 assert(!ReadyToStrike(5,6,0,false,60.f,63.f));
 assert(!ReadyToStrike(5,4,0,true,60.f,63.f));
 assert(!ReadyToStrike(5,4,0,false,64.f,63.f));
 std::cout<<"PASS replay respects contact range, fire edges and reload\n";
 Options bounce{};
 bounce.bounce=true; bounce.brakeDir=-1; bounce.cap=2;
 d=Search(manual,bounce,[](Candidate p,int,int h){
  return p.action.dir==-1 && !At(p,1).dir ? Outcome{h,true,0} : Outcome{1,true,1};
 });
 assert(d.index && d.choice.turn==1);
 std::cout<<"PASS short braking after impact within two trials\n";
 Options rope{};
 rope.horizon=24;
 rope.anchors[0]={0,0,1,0,-400};
 rope.anchors[1]={0,0,1,400,0};
 rope.anchors[2]={0,0,1,-400,0};
 rope.count=3;
 auto plans=Generate(manual,rope);
 bool triple=false;
 for(int i=0;i<plans.size;i++){
  auto p=plans.data[i];
  if(p.third>=rope.horizon) continue;
  triple=true;
  auto q=p;
  for(int tick=0;tick<rope.horizon;tick++){
   assert(Same(At(q,0),At(p,tick)));
   q=Shift(q);
  }
  assert(!At(p,p.third-1).hook && At(p,p.third).hook);
 }
 assert(triple);
 rope.rehook=false;
 plans=Generate({0,0,1,80,-90},rope);
 for(int i=0;i<plans.size;i++)assert(plans.data[i].refire==51 && plans.data[i].third==51);
 std::cout<<"PASS three launches and disabled rehook\n";
 rope.aim=false;
 plans=Generate(manual,rope);
 for(int i=0;i<plans.size;i++)for(int j=0;j<24;j++){
  auto out=At(plans.data[i],j);assert(out.x==manual.x && out.y==manual.y);
 }
 std::cout<<"PASS all manual fire aim coordinates preserved\n";
 // The priority is an invariant, not a score bonus. Even an emergency
 // that can only be solved by releasing must preserve the manual hook.
 // Attachment state, not just the pressed button, selects the restriction.
 assert(PlayerHookPriority(true,1,true,2,0));
 assert(!PlayerHookPriority(false,1,true,2,0));
 assert(!PlayerHookPriority(true,0,true,2,0));
 assert(!PlayerHookPriority(true,1,true,-1,0));
 assert(!PlayerHookPriority(true,1,false,2,0));
 assert(!PlayerHookPriority(true,1,true,0,0));
 const Action held{1,0,1,80,-90};
 Options priority{};
 priority.manualHookPriority=true;
 priority.horizon=24;priority.cap=96;priority.mode=4;
 priority.emergency=priority.lifting=priority.recast=priority.combo=true;
 priority.anchors[0]={0,0,1,0,-400};priority.anchors[1]={0,0,1,-400,0};priority.count=2;
 priority.reuse=true;priority.prior={held};priority.prior.drop=2;
 auto locked=Generate(held,priority);
 bool steering=false,jumping=false;
 for(int i=0;i<locked.size;i++){
  const auto p=locked.data[i];
  assert(KeepsManualHook(p,held));
  for(int t=0;t<80;t++){
   const auto a=At(p,t);
   assert(a.hook==1 && a.x==held.x && a.y==held.y);
   steering|=a.dir!=held.dir;jumping|=a.jump!=held.jump;
  }
 }
 assert(steering && jumping);
 for(int horizon=1;horizon<=50;++horizon){
  priority.horizon=horizon;
  d=Search(held,priority,[&](Candidate p,int,int h){
   assert(KeepsManualHook(p,held));
   return p.action.dir==-1 ? Outcome{h,true,0} : Outcome{0,true,1};
  });
  assert(d.index && d.best.safe==horizon && KeepsManualHook(d.choice,held));
 }
 d=Search(held,priority,[&](Candidate p,int,int h){
  return !p.action.hook ? Outcome{h,true,0}:Outcome{0,true,1};
 });
 assert(!d.index && At(d.choice,0).hook==1);
 priority.manualHookPriority=PlayerHookPriority(true,held.hook,true,-1,0);
 priority.combo=priority.recast=false;priority.reuse=false;priority.cap=96;
 d=Search(held,priority,[](Candidate p,int,int h){
  return !p.action.hook?Outcome{h,true,0}:Outcome{0,true,1};
 });
 assert(d.index && !At(d.choice,0).hook);
 // Releasing the button lifts the restriction immediately.
 priority.manualHookPriority=true;
 const Action released{1,0,0,80,-90};
 assert(KeepsManualHook({{1,0,1,0,-400}},released));
 d=Search(released,priority,[](Candidate p,int,int h){
  return p.action.hook?Outcome{h,true,0}:Outcome{0,true,1};
 });
 assert(d.index && At(d.choice,0).hook);
 std::cout<<"PASS player-only hook priority: attachment state, full plans, emergency, steering, jumping, release and toggle\n";
 // A deferred air jump must generate exactly one edge as the plan ages.
 const Action descent{0,0,0,123,1};
 for(int tick=1;tick<=20;tick++){
  Candidate delayed{descent};
  delayed.release=3;delayed.second=tick;
  for(int t=0;t<=tick+2;t++){
   assert(At(delayed,0).jump==(t==tick));
   delayed=Shift(delayed);
  }
 }
 for(int failure=0;failure<4;failure++){
  Options options{};
  options.coast=3;options.cap=2;
  d=Search(descent,options,[&](Candidate p,int index,int h){
   if(!index)return Outcome{4,true,1};
   assert(Same(At(p,0),descent) && At(p,3).jump && !At(p,4).jump);
   Outcome v{h,failure!=1,0};
   v.nominal=h;v.future=failure==2?6000:0;v.discarded=failure==3;
   return v;
  });
  assert((d.index!=0)==(failure==0));
  assert(d.aborted==(failure==1));
 }
 std::cout<<"PASS delayed jump timing, budget, tail and discontinuity guards\n";
}
