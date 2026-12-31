#pragma once
#include "hammer_logic.h"
#include <array>
#include <engine/shared/config.h>
#include <game/client/prediction/entities/character.h>

class CAutoHammer
{
	avoid_hammer::FireCounter m_Counter;
public:
	void Reset() { m_Counter.Reset(); }
	// Practice aid for servers where automation is permitted.
	bool Apply(CGameWorld &world, int id, CNetObj_PlayerInput &input, bool eligible)
	{
		using namespace avoid_hammer;
		if(!eligible || !m_Counter.Ready(world.GameTick(),input.m_Fire)) return false;
		auto *local = world.GetCharacterById(id);
		if(!local || !local->AvoidHammerReady() || local->HammerHitDisabled() ||
			local->m_FreezeTime || local->Core()->m_DeepFrozen ||
			local->Core()->m_LiveFrozen ||
			(input.m_Hook && local->Core()->m_HookState != HOOK_GRABBED) ||
			(input.m_WantedWeapon && input.m_WantedWeapon != WEAPON_HAMMER+1)) return false;

		const auto origin = local->GetPos();
		const float radius = local->GetProximityRadius();
		struct Nearby { float x, y, dist2, hitRadius; };
		std::array<Nearby, MAX_CLIENTS> targets, protectedPlayers;
		int n=0, protectedCount=0;
		const bool strict = g_Config.m_ClAvoidIgnoreFrozen;
		for(int i=0; i<MAX_CLIENTS; ++i)
		{
			auto *p = world.GetCharacterById(i);
			if(!p || p == local || !local->CanCollide(i)) continue;
			const auto d = p->GetPos()-origin;
			const float dist2 = Squared(d.x,d.y);
			const float hitRadius = radius*0.5f+p->GetProximityRadius();
			const float reach = radius*0.75f+hitRadius;
			if(strict && Frozen(p->m_FreezeTime,p->Core()->m_DeepFrozen,p->Core()->m_LiveFrozen))
			{
				if(dist2 < (reach+0.25f)*(reach+0.25f))
					protectedPlayers[protectedCount++]={d.x,d.y,dist2,hitRadius};
				continue;
			}
			if(dist2 >= reach*reach) continue;
			targets[n++]={d.x,d.y,dist2,hitRadius};
		}
		const Aim manual{input.m_TargetX,input.m_TargetY};
		const auto safeHit = [&](Aim aim,const Nearby &target) {
			if(!aim.x && !aim.y) return false;
			const auto center=Center(aim,radius);
			if(!InCircle(center,target.x,target.y,target.hitRadius)) return false;
			for(int i=0; i<protectedCount; ++i)
			{
				const auto &p=protectedPlayers[i];
				if(Protected(center,p.x,p.y,p.hitRadius)) return false;
			}
			return true;
		};
		float best=1e30f;
		Aim chosen{};
		bool found=false;
		for(int i=0; i<n; ++i)
		{
			const auto &t=targets[i];
			if(t.dist2 >= best) continue;
			// A safe manual angle may still work when the centered swing
			// would hit a frozen tee. Evaluate each direction independently.
			if(safeHit(manual,t)) chosen=manual;
			else
			{
				auto aim=Toward(t.x,t.y);
				if(!safeHit(aim,t) && (!protectedCount || !SideSwing(t.x,t.y,
					[&](Aim candidate){return safeHit(candidate,t);},aim)))continue;
				chosen=aim;
			}
			best=t.dist2;
			found=true;
		}
		if(!found || !m_Counter.Pulse(world.GameTick(),input.m_Fire,INPUT_STATE_MASK)) return false;
		input.m_TargetX=chosen.x;
		input.m_TargetY=chosen.y;
		return true;
	}
};
