#include "avoid_search.h"
#include <cassert>
#include <iostream>
using namespace avoid;
int main(){
 const Action manual{1,0,0,100,0}; Options o{20,2,true,true,true,true};
 o.anchors[0]={0,0,1,0,-200};o.count=1;
 auto d=Search(manual,o,[](Candidate,int,int h){return Outcome{h,true,0};});assert(d.index==0&&d.simulations==1);std::cout<<"PASS safe manual input is untouched\n";
 d=Search(manual,o,[](Candidate c,int,int h){return c.action.dir==-1?Outcome{h,true,0}:Outcome{3,true,1};});assert(d.choice.action.dir==-1&&d.best.safe==20);std::cout<<"PASS selects safer counter-movement\n";
 d=Search(manual,o,[](Candidate c,int,int h){return c.action.hook&&c.action.y<0?Outcome{h,true,0}:Outcome{1,true,1};});assert(d.choice.action.hook&&d.choice.action.y<0);std::cout<<"PASS selects alternate hook direction\n";
 d=Search(manual,o,[](Candidate c,int,int h){return At(c,0).jump==0&&At(c,1).jump==1?Outcome{h,true,0}:Outcome{2,true,1};});assert(d.choice.release==2);std::cout<<"PASS release/press jump sequence\n";
 d=Search(manual,o,[](Candidate,int i,int){return i?Outcome{19,false,0}:Outcome{2,true,1};});assert(d.index==0&&d.simulations==2);std::cout<<"PASS incomplete simulation rejected\n";
 d=Search(manual,o,[](Candidate,int,int){return Outcome{2,true,0};});assert(d.index==0&&d.simulations==1);std::cout<<"PASS disabled hazard ignored\n";
 Options off{20,2,false,false,false,false};assert(Generate(manual,off).size==1);std::cout<<"PASS feature toggles preserve manual input\n";
 d=Search(manual,o,[](Candidate,int,int){return Outcome{2,true,1};});assert(d.index==0&&d.simulations<=64);std::cout<<"PASS no benefit means no override, simulation cap respected\n";
 for(int mode=0;mode<3;mode++){o.mode=mode;d=Search(manual,o,[](Candidate,int,int){return Outcome{0,true,1};});assert(d.simulations<=(mode==0?12:mode==1?28:64));}
 std::cout<<"PASS all mode budgets\n";
 o.horizon=500;d=Search(manual,o,[](Candidate,int,int h){assert(h==50);return Outcome{h,true,0};});assert(d.index==0);std::cout<<"PASS horizon clamp\n";
 Candidate twice{{1,1,0,100,0},3};assert(At(twice,0).jump&& !At(twice,1).jump&&At(twice,2).jump&&!At(twice,3).jump);std::cout<<"PASS double jump input sequence\n";
}
