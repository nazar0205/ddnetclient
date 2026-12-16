#!/usr/bin/env python3
"""Apply the Avoid add-on to a compatible DDNet checkout. No network use."""
import argparse, json, pathlib, sys, re
HERE=pathlib.Path(__file__).resolve().parent
P=argparse.ArgumentParser(); P.add_argument('checkout',type=pathlib.Path); P.add_argument('--check',action='store_true'); a=P.parse_args(); root=a.checkout.resolve()
changes={}
def get(p):
    if p not in changes: changes[p]=(root/p).read_text(encoding='utf-8')
    return changes[p]
def replace(p,old,new):
    s=get(p)
    if s.count(old)!=1: raise ValueError(f'{p}: expected exactly one matching source anchor: {old[:90]!r}, found {s.count(old)}')
    changes[p]=s.replace(old,new,1)
try:
    import physics, settings, hammer, hook_aim, dummy_ai, air_hold
    physics.install(get, replace, changes)
    ch='src/game/client/components/controls.h';replace(ch,'#include <game/client/component.h>','#include <game/client/component.h>\n#include <game/client/avoid/avoid.h>')
    replace(ch,'\tCControls();','\tCAvoid m_Avoid;\n\tCAiBudget m_AiBudget;\n\tbool m_aAvoidApplied[NUM_DUMMIES]{};\n\tCControls();')
    cc='src/game/client/components/controls.cpp'
    anchor = '\t// copy and return size'
    replace(cc,anchor,'''	CNetObj_PlayerInput EffectiveInput = m_aInputData[g_Config.m_ClDummy];
	bool Applied = false;
	if(g_Config.m_ClAvoid && !g_Config.m_DbgStress && (EffectiveInput.m_PlayerFlags & PLAYERFLAG_PLAYING) &&
		!GameClient()->m_Snap.m_SpecInfo.m_Active && GameClient()->m_Snap.m_pLocalCharacter &&
		GameClient()->m_Snap.m_pGameInfoObj && !(GameClient()->m_Snap.m_pGameInfoObj->m_GameStateFlags & (GAMESTATEFLAG_PAUSED | GAMESTATEFLAG_GAMEOVER)) &&
		Client()->State() == IClient::STATE_ONLINE)
	{
		const int Lead = Client()->PredGameTick(g_Config.m_ClDummy) - Client()->GameTick(g_Config.m_ClDummy);
		Applied = m_Avoid.Override(GameClient()->m_PredictedWorld, GameClient()->m_Snap.m_LocalClientId,
			EffectiveInput, Lead, Client()->FrameTimeAverage(),
			EffectiveInput.m_Fire != m_aLastData[g_Config.m_ClDummy].m_Fire, &m_AiBudget);
	}
	else
		m_Avoid.Reset();
	Send = Send || Applied || m_aAvoidApplied[g_Config.m_ClDummy];
	m_aAvoidApplied[g_Config.m_ClDummy] = Applied;
''' + anchor)
    replace(cc,'\tm_LastSendTime = time_get();\n\tmem_copy(pData, &m_aInputData[g_Config.m_ClDummy], sizeof(m_aInputData[0]));','\tm_LastSendTime = time_get();\n\tmem_copy(pData, &EffectiveInput, sizeof(EffectiveInput));')
    replace(cc,'void CControls::OnReset()\n{','void CControls::OnReset()\n{\n\tm_Avoid.Reset();\n\tstd::fill(std::begin(m_aAvoidApplied), std::end(m_aAvoidApplied), false);')
    replace(cc,'void CControls::OnPlayerDeath()\n{','void CControls::OnPlayerDeath()\n{\n\tm_Avoid.Reset();')
    hud='src/game/client/components/hud.cpp'
    anchor='\t\t\tif(g_Config.m_ClShowhudHealthAmmo)'
    replace(hud,anchor,'''			if(g_Config.m_ClAvoidPerformanceHud && Client()->State()==IClient::STATE_ONLINE)
				TextRender()->Text(5.0f,121.0f,6.0f,GameClient()->m_Controls.m_AiBudget.Line(),-1.0f);
			if(g_Config.m_ClAvoid && g_Config.m_ClAvoidPerformanceHud && Client()->State() == IClient::STATE_ONLINE)
			{
				auto &Avoid = GameClient()->m_Controls.m_Avoid;
				TextRender()->Text(5.0f, 93.0f, 6.0f, Avoid.Status(), -1.0f);
				TextRender()->Text(5.0f, 100.0f, 6.0f, Avoid.Performance(), -1.0f);
			}
''' + anchor)
    players='src/game/client/components/players.cpp'
    anchor='void CPlayers::OnRender()\n{\n\tif(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)\n\t\treturn;'
    replace(players,anchor,anchor+'\n\tif(Client()->State() == IClient::STATE_ONLINE && !GameClient()->m_Snap.m_SpecInfo.m_Active)\n\t\tGameClient()->m_Controls.m_Avoid.Render(Graphics());')
    mh='src/game/client/components/menus.h'; replace(mh,'\t\tSETTINGS_CREDITS,','\t\tSETTINGS_CREDITS,\n\t\tSETTINGS_AVOID,'); replace(mh,'\tvoid RenderSettingsDDNet(CUIRect MainView);','\tvoid RenderSettingsDDNet(CUIRect MainView);\n\tvoid RenderSettingsAvoid(CUIRect MainView);')
    mc='src/game/client/components/menus_settings.cpp';replace(mc,'Localize("Credits")};','Localize("Credits"),\n\t\t"Avoid"};');replace(mc,'\telse if(g_Config.m_UiSettingsPage == SETTINGS_CREDITS)','\telse if(g_Config.m_UiSettingsPage == SETTINGS_AVOID)\n\t{\n\t\tGameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_DDNET);\n\t\tRenderSettingsAvoid(MainView);\n\t}\n\telse if(g_Config.m_UiSettingsPage == SETTINGS_CREDITS)')
    replace(mc,'TabBar.HSplitTop(10.0f, nullptr, &TabBar);\n\t\tTabBar.HSplitTop(26.0f, &Button, &TabBar);','TabBar.HSplitTop(5.0f, nullptr, &TabBar);\n\t\tTabBar.HSplitTop(24.0f, &Button, &TabBar);')
    settings.install(replace, changes, mc)
    hammer.install(replace)
    hook_aim.install(replace)
    import legion_network
    legion_network.install(get, replace)
    dummy_ai.install(replace)
    air_hold.install(replace)
    import obsidian
    obsidian.install_controls(replace, changes, get)
    tp='data/touch_controls.json'; touch=json.loads(get(tp)); touch['touch-buttons'].append({'x':600000,'y':16667,'w':125000,'h':100000,'shape':'rect','visibilities':['ingame'],'behavior':{'type':'bind','label':'Avoid','label-type':'plain','command':'toggle cl_avoid 0 1'}});touch['touch-buttons'].append({'x':600000,'y':133333,'w':125000,'h':100000,'shape':'rect','visibilities':['ingame'],'behavior':{'type':'bind','label':'HOLD','label-type':'plain','command':'toggle cl_avoid_air_hold 0 1'}});changes[tp]=json.dumps(touch,ensure_ascii=False,indent='\t')+'\n'
    for n in ('ai_budget.h','avoid.h','avoid_search.h','hammer.h','hammer_logic.h','hook_aim.h','hook_aim_logic.h','dummy_ai.h','dummy_logic.h','air_hold.h'):
        p='src/game/client/avoid/'+n
        if (root/p).exists():raise ValueError(f'{p} already exists')
        changes[p]=(HERE/'module'/n).read_text()
    print('All source anchors matched. Files:',*changes.keys(),sep='\n  ')
    if not a.check:
        for p,s in changes.items():
            target=root/p;target.parent.mkdir(parents=True,exist_ok=True);target.write_text(s,encoding='utf-8')
        print('Applied. Review git diff and compile before use.')
except (OSError,ValueError,KeyError) as e:
    sys.exit('No changes applied during anchor validation: '+str(e))
