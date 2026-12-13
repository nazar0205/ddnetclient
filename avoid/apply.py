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
    cfg='src/engine/shared/config_variables.h'
    flags=[('','avoid',0,'Avoid enabled'),('Prediction','avoid_prediction',20,'Prediction ticks'),('Mode','avoid_mode',1,'0 Soft, 1 Normal, 2 Strong')]
    for suffix in ['AutoMove','AutoJump','AutoHook','AutoAim','AntiPull','AntiHammer','AntiPush','AntiFall','AntiFly','AntiDeath','DrawPrediction']:
        name=re.sub(r'(?<!^)(?=[A-Z])','_',suffix).lower();flags.append((suffix,'avoid_'+name,0 if suffix=='DrawPrediction' else 1,suffix))
    config='\n'.join(f'MACRO_CONFIG_INT(ClAvoid{s}, cl_{n}, {d}, {1 if s=="Prediction" else 0}, {50 if s=="Prediction" else 2 if s=="Mode" else 1}, CFGFLAG_CLIENT | CFGFLAG_SAVE, "{label}")' for s,n,d,label in flags)
    anchor='MACRO_CONFIG_INT(UiSettingsPage, ui_settings_page, 0, 0, 10, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Interface settings page")'
    replace(cfg,anchor,anchor.replace('0, 0, 10,','0, 0, 11,')+'\n'+config)
    h='src/game/client/prediction/gameworld.h'
    replace(h,'\tvoid CopyWorld(CGameWorld *pFrom);','\tvoid CopyWorld(CGameWorld *pFrom);\n\tvoid CopyWorldAvoid(CGameWorld *pFrom);\n\tint m_AvoidTargetId = -1;\n\tbool m_AvoidHammerHit = false;')
    cpp='src/game/client/prediction/gameworld.cpp'; s=get(cpp)
    start=s.index('void CGameWorld::CopyWorld(CGameWorld *pFrom)'); end=s.index('\nCEntity *CGameWorld::FindMatch',start)
    clone=s[start:end].replace('CGameWorld::CopyWorld(', 'CGameWorld::CopyWorldAvoid(',1)
    old='\tm_pParent = pFrom;\n\tif(m_pParent->m_pChild && m_pParent->m_pChild != this)\n\t\tm_pParent->m_pChild->m_IsValidCopy = false;\n\tpFrom->m_pChild = this;'
    if clone.count(old)!=1:raise ValueError('CopyWorld parent links changed')
    clone=clone.replace(old,'\tm_pParent = nullptr;\n\tm_pChild = nullptr;\n\tm_LocalClientId = -1;')
    old='\t\t\t\tpCopy->m_pParent = pEnt;\n\t\t\t\tpEnt->m_pChild = pCopy;'
    if clone.count(old)!=1:raise ValueError('CopyWorld entity links changed')
    clone=clone.replace(old,'\t\t\t\tpCopy->m_pParent = nullptr;\n\t\t\t\tpCopy->m_pChild = nullptr;').replace('m_PredictedEvents = pFrom->m_PredictedEvents;', 'm_PredictedEvents.clear();')
    changes[cpp]=s[:end]+'\n'+clone+s[end:]
    char='src/game/client/prediction/entities/character.cpp'
    anchor='bool CCharacter::TakeDamage(vec2 Force, int Dmg, int From, int Weapon)\n{'
    replace(char,anchor,anchor+'\n\tif(Weapon == WEAPON_HAMMER && From != GetCid() && GameWorld()->m_AvoidTargetId == GetCid())\n\t\tGameWorld()->m_AvoidHammerHit = true;')
    ch='src/game/client/components/controls.h';replace(ch,'#include <game/client/component.h>','#include <game/client/component.h>\n#include <game/client/avoid/avoid.h>')
    replace(ch,'\tCControls();','\tCAvoid m_Avoid;\n\tbool m_AvoidWasApplied = false;\n\tCControls();')
    cc='src/game/client/components/controls.cpp'
    replace(cc,'int CControls::SnapInput(int *pData)\n{','int CControls::SnapInput(int *pData)\n{\n\tCNetObj_PlayerInput AvoidManual{};\n\tbool AvoidApplied = false;')
    anchor='\t\t// check if we need to send input'
    replace(cc,anchor,'''\t\t// Avoid works on an input copy; original touch/keyboard state is restored below.
\t\tif(g_Config.m_ClAvoid && !g_Config.m_DbgStress && !GameClient()->m_Snap.m_SpecInfo.m_Active && GameClient()->m_Snap.m_pLocalCharacter && Client()->State() == IClient::STATE_ONLINE)
\t\t{
\t\t\tAvoidManual = m_aInputData[g_Config.m_ClDummy];
\t\t\tAvoidApplied = m_Avoid.Override(GameClient()->m_PredictedWorld, GameClient()->m_Snap.m_LocalClientId, m_aInputData[g_Config.m_ClDummy]);
\t\t}
\t\telse
\t\t\tm_Avoid.Reset();
\t\t// Send aim changes too when Avoid takes over a hook.
\t\tif(AvoidApplied)
\t\t\tSend = Send || m_aInputData[g_Config.m_ClDummy].m_TargetX != m_aLastData[g_Config.m_ClDummy].m_TargetX || m_aInputData[g_Config.m_ClDummy].m_TargetY != m_aLastData[g_Config.m_ClDummy].m_TargetY;

'''+anchor)
    replace(cc,'\t// copy and return size\n\tm_aLastData[g_Config.m_ClDummy] = m_aInputData[g_Config.m_ClDummy];','\t// copy and return size\n\tconst CNetObj_PlayerInput EffectiveInput = m_aInputData[g_Config.m_ClDummy];\n\tm_aLastData[g_Config.m_ClDummy] = EffectiveInput;\n\tSend = Send || m_AvoidWasApplied || AvoidApplied;\n\tm_AvoidWasApplied = AvoidApplied;\n\tif(AvoidApplied)\n\t\tm_aInputData[g_Config.m_ClDummy] = AvoidManual;')
    replace(cc,'\tm_LastSendTime = time_get();\n\tmem_copy(pData, &m_aInputData[g_Config.m_ClDummy], sizeof(m_aInputData[0]));','\tm_LastSendTime = time_get();\n\tmem_copy(pData, &EffectiveInput, sizeof(EffectiveInput));')
    replace(cc,'void CControls::OnReset()\n{','void CControls::OnReset()\n{\n\tm_Avoid.Reset();\n\tm_AvoidWasApplied = false;')
    replace(cc,'\t\t// set the target anyway though','\t\tm_Avoid.Reset();\n\t\t// set the target anyway though')
    players='src/game/client/components/players.cpp'
    anchor='void CPlayers::OnRender()\n{\n\tif(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)\n\t\treturn;'
    replace(players,anchor,anchor+'\n\tif(Client()->State() == IClient::STATE_ONLINE && !GameClient()->m_Snap.m_SpecInfo.m_Active)\n\t\tGameClient()->m_Controls.m_Avoid.Render(Graphics());')
    mh='src/game/client/components/menus.h'; replace(mh,'\t\tSETTINGS_CREDITS,','\t\tSETTINGS_CREDITS,\n\t\tSETTINGS_AVOID,'); replace(mh,'\tvoid RenderSettingsDDNet(CUIRect MainView);','\tvoid RenderSettingsDDNet(CUIRect MainView);\n\tvoid RenderSettingsAvoid(CUIRect MainView);')
    mc='src/game/client/components/menus_settings.cpp';replace(mc,'Localize("Credits")};','Localize("Credits"),\n\t\t"Avoid"};');replace(mc,'\telse if(g_Config.m_UiSettingsPage == SETTINGS_CREDITS)','\telse if(g_Config.m_UiSettingsPage == SETTINGS_AVOID)\n\t{\n\t\tGameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_DDNET);\n\t\tRenderSettingsAvoid(MainView);\n\t}\n\telse if(g_Config.m_UiSettingsPage == SETTINGS_CREDITS)')
    replace(mc,'TabBar.HSplitTop(10.0f, nullptr, &TabBar);\n\t\tTabBar.HSplitTop(26.0f, &Button, &TabBar);','TabBar.HSplitTop(5.0f, nullptr, &TabBar);\n\t\tTabBar.HSplitTop(24.0f, &Button, &TabBar);')
    menu='''\nvoid CMenus::RenderSettingsAvoid(CUIRect MainView)
{
 CUIRect Left, Right, Button;
 MainView.VSplitMid(&Left, &Right, 12.0f);
 auto Check = [&](CUIRect &Column, int &Value, const char *pLabel) {
  Column.HSplitTop(24.0f, &Button, &Column);
  if(DoButton_CheckBox(&Value, pLabel, Value, &Button)) Value ^= 1;
 };
 Check(Left, g_Config.m_ClAvoid, "Avoid ON/OFF");
 Left.HSplitTop(24.0f, &Button, &Left);
 Ui()->DoScrollbarOption(&g_Config.m_ClAvoidPrediction, &g_Config.m_ClAvoidPrediction, &Button, "Prediction (ticks)", 1, 50);
 static CButtonContainer s_Mode;
 const char *apModes[] = {"Mode: Soft", "Mode: Normal", "Mode: Strong"};
 Left.HSplitTop(24.0f, &Button, &Left);
 if(DoButton_Menu(&s_Mode, apModes[g_Config.m_ClAvoidMode], 0, &Button)) g_Config.m_ClAvoidMode = (g_Config.m_ClAvoidMode + 1) % 3;
'''
    for suffix,_,_,_ in flags[3:]:
        label=re.sub(r'(?<!^)(?=[A-Z])',' ',suffix)
        menu+=f' Check({"Left" if suffix.startswith("Auto") or suffix=="DrawPrediction" else "Right"}, g_Config.m_ClAvoid{suffix}, "{label}");\n'
    changes[mc]+=menu+'}\n'
    tp='data/touch_controls.json'; touch=json.loads(get(tp)); touch['touch-buttons'].append({'x':600000,'y':16667,'w':125000,'h':100000,'shape':'rect','visibilities':['ingame'],'behavior':{'type':'bind','label':'Avoid','label-type':'plain','command':'toggle cl_avoid 0 1'}});changes[tp]=json.dumps(touch,ensure_ascii=False,indent='\t')+'\n'
    for n in ('avoid.h','avoid_search.h'):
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
