#pragma once
#include "hammer_logic.h"
#include <engine/shared/config.h>
#include <game/client/prediction/entities/character.h>

class CAutoHammer
{
	avoid_hammer::FireCounter m_Counter;
public:
	// Practice aid for servers where automation is permitted.
	bool Apply(CGameWorld &world, int id, CNetObj_PlayerInput &input, bool eligible)
	{
		const int manualFire = input.m_Fire;
		bool fired = false;
		auto *local = eligible ? world.GetCharacterById(id) : nullptr;
		if(local && local->AvoidHammerReady() && !local->HammerHitDisabled() &&
			!local->m_FreezeTime && !local->Core()->m_DeepFrozen &&
			!local->Core()->m_LiveFrozen && !(manualFire&1) &&
			(!input.m_Hook || local->Core()->m_HookState == HOOK_GRABBED) &&
			(!input.m_WantedWeapon || input.m_WantedWeapon == WEAPON_HAMMER+1))
		{
			const auto origin = local->GetPos();
			const float radius = local->GetProximityRadius();
			float best = 1e9f;
			avoid_hammer::Aim chosen{};
			bool found = false;
			for(int i=0; i<MAX_CLIENTS; ++i)
			{
				auto *p = world.GetCharacterById(i);
				if(!p || p == local || !local->CanCollide(i)) continue;
				if(g_Config.m_ClAvoidIgnoreFrozen &&
					avoid_hammer::Frozen(p->m_FreezeTime, p->Core()->m_DeepFrozen, p->Core()->m_LiveFrozen)) continue;
				const auto delta = p->GetPos()-origin;
				const float dist = length(delta);
				if(dist >= best) continue;
				const auto aim = avoid_hammer::Toward(delta.x,delta.y);
				if(!avoid_hammer::Hits(aim,delta.x,delta.y,radius,p->GetProximityRadius())) continue;
				chosen=aim;
				best=dist;
				found=true;
			}
			if(found && m_Counter.Pulse(world.GameTick(),manualFire,INPUT_STATE_MASK))
			{
				input.m_TargetX=chosen.x;
				input.m_TargetY=chosen.y;
				fired=true;
			}
		}
		input.m_Fire=m_Counter.Wire(manualFire,INPUT_STATE_MASK);
		return fired;
	}
};
