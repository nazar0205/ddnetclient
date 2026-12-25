// Both decisions are made against the same immutable pre-input snapshot.
// Rotate both the physical side and input priority, keeping map and RNG fixed.
#define DECLARE_PEER(rev) \
 void *CreatePeer##rev(); void DeletePeer##rev(void *); \
 CNetObj_PlayerInput PlayPeer##rev(void *,CGameWorld &,int,CNetObj_PlayerInput,int)
DECLARE_PEER(122);
DECLARE_PEER(123);

static void ApplyPair(CGameWorld &w,CNetObj_PlayerInput (&commands)[2])
{
	for(int id=0;id<2;++id)w.GetCharacterById(id)->OnDirectInput(&commands[id]);
	++w.m_GameTick;
	for(int id=0;id<2;++id)w.GetCharacterById(id)->OnPredictedInput(&commands[id]);
	w.Tick();
}

static void Duel(unsigned seed,int policy,int revision,int swap,bool trace)
{
	unsigned rng=seed;
	auto draw=[&](unsigned n){rng=rng*1664525u+1013904223u;return int((rng>>8)%n);};
	AvoidFixture f(16);
	delete f.w.GetCharacterById(0);
	f.hammer=true;
	int layout=draw(5),roof=8+draw(5),left=8+draw(5),right=20+draw(4);
	const int center=(left+right+1)*16;
	f.Row(roof,TILE_SOLID);
	f.Column(left,TILE_FREEZE);f.Column(right,TILE_FREEZE);
	if(layout==1)f.Row(15,TILE_FREEZE);
	if(layout==2)for(int j=-1;j<=1;++j)f.front[16*f.W+center/32+j].m_Index=TILE_FREEZE;
	if(layout==3)f.tiles[17*f.W+center/32].m_Index=TILE_SOLID;
	if(layout==4)for(int j=-1;j<=1;++j)f.tiles[14*f.W+center/32+j].m_Index=TILE_SOLID;
	// Independent, previously unseen family of maps for the release check.
	if(std::getenv("LEAGUE_EXTRA"))
	{
		layout=5+draw(3);
		if(layout==5)for(int j=-2;j<=2;++j)f.front[16*f.W+center/32+j].m_Index=TILE_FREEZE;
		if(layout==6)for(int j=-3;j<=3;++j)f.tiles[15*f.W+center/32+j].m_Index=j?TILE_SOLID:TILE_FREEZE;
		if(layout==7)for(int y=13;y<=15;++y)f.front[y*f.W+center/32].m_Index=TILE_FREEZE;
	}
	const int gap=32+draw(44);
	for(int id=0;id<2;++id)
	{
		const int side=id?1:-1;
		auto *p=f.Spawn(id,center+side*gap,561,-side*draw(7),0);
		p->m_IsLocal=true;
	}
	f.w.m_AvoidTargetId=f.w.m_LocalClientId=0;
	f.w.m_AvoidStrikeTarget=1;
	void *peer=revision==122?CreatePeer122():CreatePeer123();
	CDummyAI actor;
	// 16 runs the actual pinned controller rather than a policy ablation.
	void *reference=policy==16?CreatePeer123():nullptr;
	if(!reference)actor.SetLeaguePolicy(policy);
	const int budget=650+draw(650);
	CNetObj_PlayerInput in[2]={f.manual,f.manual};
	CGameWorld shadow;
	shadow.CopyWorldAvoid(&f.w);
	std::array<bool,MAX_CLIENTS> allies{};
	int idle=0,streak=0,attached=0,t=0,result=0,checked=0;
	for(;t<90;++t)
	{
		const auto before=in[swap];
		in[swap]=reference?PlayPeer123(reference,f.w,swap,before,budget):actor.Step(f.w,swap,swap,dummy_ai::Aggressive,allies,before,.016f,nullptr,false,budget,false);
		in[1-swap]=(revision==122?PlayPeer122:PlayPeer123)(peer,f.w,1-swap,in[1-swap],budget);
		CNetObj_PlayerInput replay[2]={in[0],in[1]};
		ApplyPair(f.w,in);
		ApplyPair(shadow,replay);
		for(int j=0;j<2;++j)
		{
			auto *a=f.w.GetCharacterById(j),*b=shadow.GetCharacterById(j);
			Require(a && b && a->GetPos()==b->GetPos() && a->Core()->m_Vel==b->Core()->m_Vel &&
				a->Core()->m_HookState==b->Core()->m_HookState && a->m_FreezeTime==b->m_FreezeTime,
				"detached duel divergence");
			++checked;
		}
		auto *p=f.w.GetCharacterById(swap),*q=f.w.GetCharacterById(1-swap);
		const auto &cmd=in[swap];
		attached+=p->Core()->HookedPlayer()==1-swap;
		streak=!cmd.m_Direction && !cmd.m_Hook && !cmd.m_Jump && cmd.m_Fire==before.m_Fire &&
			length(p->Core()->m_Vel)<.5f?streak+1:0;
		idle=std::max(idle,streak);
		if(trace)std::printf("TRACE %d %.1f %.1f %.1f %.1f %d %d %d %d %s\n",t,p->GetPos().x,p->GetPos().y,
			q->GetPos().x,q->GetPos().y,cmd.m_Direction,cmd.m_Jump,cmd.m_Hook,cmd.m_Fire,reference?"baseline123":actor.Status());
		if(p->m_FreezeTime || q->m_FreezeTime)
		{
			result=p->m_FreezeTime?-1:1;
			break;
		}
	}
	if(reference)DeletePeer123(reference);
	(revision==122?DeletePeer122:DeletePeer123)(peer);
	std::printf("DUEL %u %d %d %d %d %d %d %d %d %d\n",seed,policy,revision,swap,layout,result,
		idle,attached,checked,budget);
}
int AvoidBench()
{
#include "defaults.h"
	g_Config.m_SvFreezeDelay=3;
	g_Config.m_SvTeam=0;
	unsigned seed;
	int mask,rev,side;
	while(std::scanf("%u %d %d %d",&seed,&mask,&rev,&side)==4)
	{
		Require(mask>=0 && mask<=16 && (rev==122 || rev==123) && (side==0 || side==1),"bad duel");
		Duel(seed,mask,rev,side,std::getenv("LEAGUE_TRACE")!=nullptr);
		std::fflush(stdout);
	}
	return 0;
}
