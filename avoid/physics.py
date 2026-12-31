"""Generate isolated prediction from the pinned upstream entity copier."""

def install(get, replace, changes):
    # TileExists reads only the map at an index. Retain the upstream
    # sample coordinates, initial LastIndex=0, cap, and traversal order.
    collision = 'src/game/collision.cpp'
    anchor = '\t\tint LastIndex = 0;\n\t\tfor(int i = 0; i < End; i++)'
    replace(collision, anchor, '\t\tint PreviousProbe = -1;\n' + anchor)
    replace(collision, '\t\t\tif(TileExists(Index) && LastIndex != Index)', """
			if(Index == PreviousProbe)
				continue;
			PreviousProbe = Index;
			if(LastIndex != Index && TileExists(Index))""".lstrip('\n'))
    # Bound the swept center by maximum travel, with two world units
    # for interpolation rounding. Keep the original inner loop, order and
    # endpoint handling for every possible collision (including overlap).
    core = 'src/game/gamecore.cpp'
    anchor = '\t\t\t\tapColliders[NumColliders++] = pCharCore;'
    replace(core, anchor, """				const float Reach = Distance + PhysicalSize() + 2.0f;
				if(std::abs(pCharCore->m_Pos.x - m_Pos.x) > Reach ||
					std::abs(pCharCore->m_Pos.y - m_Pos.y) > Reach)
					continue;
""" + anchor)
    anchor = '\t\t\tint End = Distance + 1;\n\t\t\tvec2 LastPos = m_Pos;'
    replace(core, anchor, """			if(!NumColliders)
			{
				m_Pos = NewPos;
				return;
			}
""" + anchor)
    h = 'src/game/client/prediction/gameworld.h'
    anchor = '\tvoid CopyWorld(CGameWorld *pFrom);'
    replace(h, anchor, anchor + '''
	void CopyWorldAvoid(CGameWorld *pFrom);
	int m_AvoidTargetId = -1;
	bool m_AvoidHammerHit = false;
	int m_AvoidStrikeTarget = -1;
	bool m_AvoidStrikeConnected = false;
	bool m_AvoidTeleport = false;
	bool m_AvoidAmbiguous = false;
	bool m_AvoidPush = false;''')
    cpp = 'src/game/client/prediction/gameworld.cpp'
    s = get(cpp)
    start = s.index('void CGameWorld::CopyWorld(CGameWorld *pFrom)')
    end = s.index('\nCEntity *CGameWorld::FindMatch', start)
    clone = s[start:end].replace('CGameWorld::CopyWorld(', 'CGameWorld::CopyWorldAvoid(', 1)
    old = '''	m_pParent = pFrom;
	if(m_pParent->m_pChild && m_pParent->m_pChild != this)
		m_pParent->m_pChild->m_IsValidCopy = false;
	pFrom->m_pChild = this;'''
    assert clone.count(old) == 1
    clone = clone.replace(old, '''	m_pParent = nullptr;
	m_pChild = nullptr;
	m_LocalClientId = -1;
	m_AvoidStrikeTarget = -1;
	m_AvoidStrikeConnected = false;
	m_AvoidTeleport = m_AvoidAmbiguous = m_AvoidPush = m_AvoidHammerHit = false;''')
    old = '''				pCopy->m_pParent = pEnt;
				pEnt->m_pChild = pCopy;'''
    assert clone.count(old) == 1
    clone = clone.replace(old, '''				pCopy->m_pParent = nullptr;
				pCopy->m_pChild = nullptr;''')
    # Only reuse when both lists have exactly the same order and no other entities.
    # Rebind callback, world, teams and intrusive links before executing any physics.
    clone = clone.replace('m_PredictedEvents = pFrom->m_PredictedEvents;', '''m_PredictedEvents.clear();
	bool Reuse = true;
	for(int Type = 0; Type < NUM_ENTTYPES; ++Type)
		if(Type != ENTTYPE_CHARACTER && (m_apFirstEntityTypes[Type] || pFrom->m_apFirstEntityTypes[Type]))
			Reuse = false;
	auto *pSrc = pFrom->m_apFirstEntityTypes[ENTTYPE_CHARACTER];
	auto *pDst = m_apFirstEntityTypes[ENTTYPE_CHARACTER];
	while(Reuse && pSrc && pDst)
	{
		Reuse = pSrc->GetId() == pDst->GetId();
		pSrc = pSrc->m_pNextTypeEntity;
		pDst = pDst->m_pNextTypeEntity;
	}
	if(Reuse && !pSrc && !pDst)
	{
		for(auto *pEntity=m_apFirstEntityTypes[ENTTYPE_CHARACTER]; pEntity; pEntity=pEntity->m_pNextTypeEntity)
		{
			auto *pChar=static_cast<CCharacter *>(pEntity);
			auto *pNext = pChar->m_pNextTypeEntity;
			auto *pPrev = pChar->m_pPrevTypeEntity;
			*pChar = *pFrom->GetCharacterById(pChar->GetCid());
			pChar->m_pNextTypeEntity = pNext;
			pChar->m_pPrevTypeEntity = pPrev;
			pChar->m_pParent = pChar->m_pChild = nullptr;
			pChar->m_pGameWorld = this;
			pChar->SetCoreWorld(this);
		}
		m_IsValidCopy = true;
		return;
	}''')
    changes[cpp] = s[:end] + '\n' + clone + s[end:]
    char = 'src/game/client/prediction/entities/character.cpp'
    anchor = 'bool CCharacter::TakeDamage(vec2 Force, int Dmg, int From, int Weapon)\n{'
    replace(char, anchor, anchor + '''
	if(Weapon == WEAPON_HAMMER && From == GameWorld()->m_AvoidTargetId &&
		GameWorld()->m_AvoidStrikeTarget == GetCid())
		GameWorld()->m_AvoidStrikeConnected = true;
	if(Weapon == WEAPON_HAMMER && From != GetCid() && GameWorld()->m_AvoidTargetId == GetCid())
		GameWorld()->m_AvoidHammerHit = true;''')
    anchor = 'm_Core.SetAntiPingInterfereCallback([this](int ClientId, bool DisallowReset) {'
    replace(char, anchor, anchor + '''
		if(DisallowReset && (GameWorld()->m_AvoidTargetId == GetCid() || GameWorld()->m_AvoidTargetId == ClientId))
			GameWorld()->m_AvoidPush = true;''')
    # Expose an input snapshot for hypothetical peer actions. SetInput alone
    # does not populate m_SavedInput, which DDRaceTick restores every tick.
    header = char[:-3] + 'h'
    replace(header, '\tvoid ResetInput();', '''	void ResetInput();
	CNetObj_PlayerInput AvoidInput() const { return m_SavedInput; }
	int AvoidReload() const { return m_ReloadTimer; }
	int AvoidFire() const { return m_LatestInput.m_Fire; }''')
    # TeleOuts normally inserts an empty map entry on a miss during hook
    # prediction. Use read-only lookups even on a malformed teleporter.
    col = 'src/game/collision.h'
    for name in ('TeleOuts', 'TeleCheckOuts'):
        old = 'const std::vector<vec2> &' + name + '(int Number) { return m_' + name + '[Number]; }'
        replace(col, old, '''const std::vector<vec2> &@NAME@(int Number) const
	{
		static const std::vector<vec2> s_Empty;
		const auto It = m_@NAME@.find(Number);
		return It == m_@NAME@.end() ? s_Empty : It->second;
	}'''.replace('@NAME@', name))
    # The pinned IntersectLineTeleWeapon never returns -1. In case this changes,
    # prevent the legacy temporary map write and flag the rollout as uncertain.
    laser = 'src/game/client/prediction/entities/laser.cpp'
    replace(laser, 'int f = 0;\n\t\t\tif(Res == -1)', '''if(Res == -1 && GameWorld()->m_AvoidTargetId >= 0)
			{
				GameWorld()->m_AvoidAmbiguous = true;
				Res = TILE_SOLID;
			}
			int f = 0;
			if(Res == -1)''')
    # Client prediction does not normally transfer characters. Use the modern
    # server semantics in the trial world only and flag unknown exit choices.
    anchor = '\n}\n\nvoid CCharacter::HandleTuneLayer()'
    replace(char, anchor, '''
	if(GameWorld()->m_AvoidTargetId < 0 || m_Core.m_Super || m_Core.m_Invincible)
		return;
	const int Normal = Collision()->IsTeleport(MapIndex);
	const int Evil = Collision()->IsEvilTeleport(MapIndex);
	const bool CheckEvil = Collision()->IsCheckEvilTeleport(MapIndex);
	const bool Check = CheckEvil || Collision()->IsCheckTeleport(MapIndex);
	if(!Normal && !Evil && !Check)
		return;
	const std::vector<vec2> *pOut = nullptr;
	if(Check)
	{
		for(int i = m_TeleCheckpoint - 1; i >= 0; --i)
		{
			pOut = &Collision()->TeleCheckOuts(i);
			if(!pOut->empty())
				break;
		}
	}
	else
		pOut = &Collision()->TeleOuts((Normal ? Normal : Evil) - 1);
	if(!pOut || pOut->size() != 1)
		GameWorld()->m_AvoidAmbiguous = true;
	if(!pOut || pOut->empty())
		return;
	if(GetCid() == GameWorld()->m_AvoidTargetId)
		GameWorld()->m_AvoidTeleport = true;
	m_Core.m_Pos = pOut->front();
	ResetHook();
	if(Evil || CheckEvil)
	{
		m_Core.m_Vel = vec2(0, 0);
		GameWorld()->ReleaseHooked(GetCid());
	}
''' + anchor)
