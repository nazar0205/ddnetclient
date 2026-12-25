// Separate translation unit for each pinned controller. Only world and
// wire objects cross the boundary. All versioned planner types stay private.
#define CONCAT_(a,b) a##b
#define CAT(a,b) CONCAT_(a,b)
#define PIN(name) CAT(name,LEAGUE_REV)
#define CDummyAI PIN(CDummyAI)
#define CAvoid PIN(CAvoid)
#define CAiBudget PIN(CAiBudget)
#define dummy_ai PIN(dummy_ai)
#define avoid PIN(avoid)
#include <game/client/avoid/dummy_ai.h>

void *PIN(CreatePeer)(){return new CDummyAI;}
void PIN(DeletePeer)(void *p){delete static_cast<CDummyAI *>(p);}
CNetObj_PlayerInput PIN(PlayPeer)(void *p,CGameWorld &w,int id,CNetObj_PlayerInput prev,int budget)
{
	std::array<bool,MAX_CLIENTS> allies{};
	return static_cast<CDummyAI *>(p)->Step(w,id,id,dummy_ai::Aggressive,allies,prev,.016f,nullptr,false,budget,false);
}
