"""One definition drives config limits, defaults, reset and the Android menu."""
import re

FLAGS = [
    ['AutoPrediction', 'AutoMove', 'AutoBrake', 'AutoJump', 'SmartDoubleJump',
     'AutoHook', 'SmartHook', 'AutoAim', 'SmartHookRelease', 'MomentumControl',
     'PingCompensation', 'EmergencyEscape', 'PrecisionEdge'],
    ['AntiPull', 'MultiPullDefense', 'AntiHammer', 'AntiPush', 'AntiFall',
     'AntiFly', 'AntiFreeze', 'AntiDeepFreeze', 'AntiLiveFreeze', 'AntiDeath',
     'AntiSpeedup', 'AntiDrag', 'AntiCombo', 'AntiBounce'],
    ['DrawPrediction', 'PerformanceHud']
]
HOOK = ['HookLock', 'SmartRehook', 'HookBrake', 'AntiSwing', 'AntiCeiling', 'AntiCeilingHook',
        'HookReserve', 'CounterHook', 'EmergencyHook', 'HookPrediction', 'ManualHookPriority']
HOOK_SLIDERS = [
    ('HookAccuracy', 48, 8, 96, 'Hook accuracy (rays)'),
    ('HookBudget', 500, 100, 2000, 'Hook search (us)'),
    ('HookStability', 50, 0, 100, 'Hook stability'),
    ('ReleaseSensitivity', 50, 0, 100, 'Release sensitivity'),
    ('RehookSensitivity', 50, 0, 100, 'Rehook sensitivity'),
    ('HookSafetyMargin', 10, 0, 64, 'Hook safety margin'),
    ('HookCandidates', 16, 2, 32, 'Max candidates'),
]
PRECISION = ['PositionHold', 'MicroBrake', 'AntiDrift', 'AntiOvershoot', 'MicroCounter', 'AutoReturn']
PRECISION_SLIDERS = [
    ('EdgeDistance', 1, 0, 32, 'Edge distance (units)'),
    ('HoldStrength', 65, 0, 100, 'Hold strength %'),
    ('MaxRetreat', 8, 0, 96, 'Max retreat (units)'),
]
SLIDERS = [
    ('Prediction', 20, 1, 50, 'Prediction (ticks)'),
    ('Sensitivity', 50, 0, 100, 'Sensitivity'),
    ('SafetyMargin', 20, 0, 96, 'Margin (units)'),
    ('ReactionThreshold', 16, 1, 50, 'React (ticks)'),
    ('SimulationBudget', 32, 1, 96, 'Simulation budget'),
    ('BudgetUs', 3500, 500, 10000, 'Time (us)'),
    ('ButtonOpacity', 65, 10, 100, 'Button opacity %'),
]
def label(name):
    return re.sub(r'(?<!^)(?=[A-Z])', ' ', name).replace('Hud','HUD')

def install(replace, changes, mc):
    options = [('', 0, 0, 1, 'Avoid enabled'), ('Mode', 1, 0, 4, 'Soft, Normal, Strong, Adaptive, Custom')] + SLIDERS + PRECISION_SLIDERS + HOOK_SLIDERS + [('AutoHammer', 0, 0, 1, 'Auto Hammer 360'), ('IgnoreFrozen', 1, 0, 1, 'Ignore frozen hammer targets'), ('HookAim', 0, 0, 1, 'Manual hook aim assist'), ('HookAimFov', 60, 1, 360, 'Hook aim FOV in degrees'), ('HookAimPredict', 1, 0, 1, 'Predict target movement'), ('HookAimDraw', 1, 0, 1, 'Draw hook aim FOV'), ('DummyMode', 0, 0, 3, 'Dummy AI Off Aggressive Guardian Hybrid'), ('DummyFollow', 300, 100, 700, 'Guardian follow distance'), ('DummyRange', 800, 200, 2000, 'Dummy target range'), ('DummyHorizon', 32, 6, 50, 'Guardian prediction ticks'), ('DummyBudget', 3000, 500, 6000, 'Dummy search budget us'), ('DummyPower', 1, 0, 2, 'Combat power Normal Strong Extreme'), ('DummyAggression', 90, 0, 100, 'Combat aggression'), ('DummyCombatHorizon', 32, 6, 100, 'Combat prediction ticks'), ('DummyCombatPredict', 1, 0, 1, 'Combat reaction prediction'), ('DummyFreezeIntel', 1, 0, 1, 'Combat freeze intelligence'), ('DummyCombo', 1, 0, 1, 'Combat multi-stage plans'), ('DummyCounter', 1, 0, 1, 'Combat counter prediction'), ('DummyNavigation', 1, 0, 1, 'Combat local navigation'), ('DummyLearning', 1, 0, 1, 'Combat session adaptation'), ('DummyAdaptive', 1, 0, 1, 'Combat adaptive CPU budget'), ('AirHold', 0, 0, 1, 'Air Hold active'), ('AirHoldTolerance', 5, 1, 32, 'Air Hold tolerance'), ('AirHoldRehook', 1, 0, 1, 'Air Hold rehook'), ('AirHoldClimb', 1, 0, 1, 'Air Hold obstacle climb'), ('AirHoldMoveSpeed', 6, 2, 10, 'Air Hold horizontal target speed'), ('DummyAutoRescue', 1, 0, 1, 'Aggressive auto rescue'), ('DummySelfDefense', 1, 0, 1, 'Shared self defense'), ('DummyPredictRescue', 1, 0, 1, 'Predict ally danger')]
    for group in FLAGS + [PRECISION, HOOK]:
        for name in group:
            options.append((name, int(name not in FLAGS[2] and name != 'ManualHookPriority'), 0, 1,
                            'Preserve manual hook attached to another player only' if name == 'ManualHookPriority' else label(name)))
    config = []
    for name, default, low, high, desc in options:
        cmd = 'cl_avoid' + ('_' + label(name).lower().replace(' ', '_') if name else '')
        flags = 'CFGFLAG_CLIENT' if name in ('DummyMode','AirHold') else 'CFGFLAG_CLIENT | CFGFLAG_SAVE'
        config.append(f'MACRO_CONFIG_INT(ClAvoid{name}, {cmd}, {default}, {low}, {high}, {flags}, "{desc}")')
    config.append('MACRO_CONFIG_STR(ClAvoidDummyWhitelist, cl_avoid_dummy_whitelist, 256, "", CFGFLAG_CLIENT, "Shared ally exact names separated by commas")')
    anchor = 'MACRO_CONFIG_INT(UiSettingsPage, ui_settings_page, 0, 0, 10, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Interface settings page")'
    replace('src/engine/shared/config_variables.h', anchor, anchor.replace('0, 0, 10,','0, 0, 11,') + '\n' + '\n'.join(config))
    menu = '''
void CMenus::RenderSettingsAvoid(CUIRect MainView)
{
	static int s_Page = 0;
	static CButtonContainer s_aTabs[10], s_Mode, s_Reset;
	const char *apTitles[] = {"General", "Actions", "Defense", "Precision", "Hook", "Hammer", "Aim", "Dummy", "Hold", "Team"};
	const char *apModes[] = {"Mode: Soft", "Mode: Normal", "Mode: Strong", "Mode: Adaptive", "Mode: Custom"};
	CUIRect Tabs, Button, Left, Right;
	MainView.HSplitTop(32.0f, &Tabs, &MainView);
	for(int i = 0; i < 10; ++i)
	{
		Tabs.VSplitLeft(MainView.w / 10.0f, &Button, &Tabs);
		Button.Margin(2.0f, &Button);
		if(DoButton_Menu(&s_aTabs[i], apTitles[i], i == s_Page, &Button))
			s_Page = i;
	}
	MainView.HSplitTop(10.0f, nullptr, &MainView);
	MainView.VSplitMid(&Left, &Right, 12.0f);
	auto Check = [&](CUIRect &Column, int &Value, const char *pLabel) {
		Column.HSplitTop(32.0f, &Button, &Column);
		if(DoButton_CheckBox(&Value, pLabel, Value, &Button))
			Value ^= 1;
	};
	Check(Left, g_Config.m_ClAvoid, "Avoid ON/OFF");
	Right.HSplitTop(29.0f, &Button, &Right);
	if(DoButton_Menu(&s_Mode, apModes[g_Config.m_ClAvoidMode], 0, &Button))
		g_Config.m_ClAvoidMode = (g_Config.m_ClAvoidMode + 1) % 5;
	Right.HSplitTop(3.0f, nullptr, &Right);
	if(s_Page == 0)
	{
'''
    for i, (name, _, low, high, title) in enumerate(SLIDERS):
        col = 'Left' if i < 4 else 'Right'
        menu += f'''		{col}.HSplitTop(32.0f, &Button, &{col});
		Ui()->DoScrollbarOption(&g_Config.m_ClAvoid{name}, &g_Config.m_ClAvoid{name}, &Button, "{title}", {low}, {high});
'''
    menu += '''		Check(Right, g_Config.m_ClAvoidAutoPrediction, "Auto Prediction");
		Check(Left, g_Config.m_ClAvoidDrawPrediction, "Draw Prediction");
		Check(Right, g_Config.m_ClAvoidPerformanceHud, "Performance HUD");
		Left.HSplitTop(30.0f, &Button, &Left);
		if(DoButton_Menu(&s_Reset, "Reset Avoid", 0, &Button))
		{
'''
    for name, default, *_ in options:
        menu += f'			g_Config.m_ClAvoid{name} = {default};\n'
    menu += '		}\n	}\n'
    for i, group in enumerate([FLAGS[0][1:], FLAGS[1]], 1):
        menu += f'	else if(s_Page == {i})\n	{{\n'
        for j, name in enumerate(group):
            col = 'Left' if j < (len(group)+1)//2 else 'Right'
            menu += f'		Check({col}, g_Config.m_ClAvoid{name}, "{label(name)}");\n'
        menu += '	}\n'
    menu += '\telse if(s_Page == 3)\n\t{\n'
    for name in ['PrecisionEdge'] + PRECISION:
        menu += f'\t\tCheck(Left, g_Config.m_ClAvoid{name}, "{label(name)}");\n'
    for name, _, low, high, title in PRECISION_SLIDERS:
        menu += f'\t\tRight.HSplitTop(32.0f, &Button, &Right);\n'
        menu += f'\t\tUi()->DoScrollbarOption(&g_Config.m_ClAvoid{name}, &g_Config.m_ClAvoid{name}, &Button, "{title}", {low}, {high});\n'
    menu += '\t}\n'
    menu += '\telse if(s_Page == 4)\n\t{\n'
    for j, name in enumerate(HOOK):
        col = 'Left' if j < 8 else 'Right'
        title = 'Manual Hook Priority (Players)' if name == 'ManualHookPriority' else label(name)
        menu += f'\t\tCheck({col}, g_Config.m_ClAvoid{name}, "{title}");\n'
    for j, (name, _, low, high, title) in enumerate(HOOK_SLIDERS):
        col = 'Left' if j == 0 else 'Right'
        menu += f'\t\t{col}.HSplitTop(29.0f, &Button, &{col});\n'
        menu += f'\t\tUi()->DoScrollbarOption(&g_Config.m_ClAvoid{name}, &g_Config.m_ClAvoid{name}, &Button, "{title}", {low}, {high});\n'
    menu += '\t}\n'
    menu += '\telse if(s_Page == 5)\n\t{\n\t\tCheck(Left, g_Config.m_ClAvoidAutoHammer, "Auto Hammer 360");\n\t\tCheck(Left, g_Config.m_ClAvoidIgnoreFrozen, "Strict Ignore Frozen");\n\t}\n'
    menu += '\telse if(s_Page == 6)\n\t{\n\t\tCheck(Left, g_Config.m_ClAvoidHookAim, "Hook Aim");\n\t\tCheck(Left, g_Config.m_ClAvoidHookAimPredict, "Predict Target");\n\t\tCheck(Left, g_Config.m_ClAvoidHookAimDraw, "Draw Aim FOV");\n\t\tRight.HSplitTop(32.0f, &Button, &Right);\n\t\tUi()->DoScrollbarOption(&g_Config.m_ClAvoidHookAimFov, &g_Config.m_ClAvoidHookAimFov, &Button, "Aim FOV (degrees)", 1, 360);\n\t}\n'
    menu += '\telse if(s_Page == 7)\n\t{\n\t\tstatic CButtonContainer s_DummyMode;\n\t\tconst char *apDummyModes[] = {"Dummy: Off", "Dummy: Aggressive", "Dummy: Guardian", "Dummy: Hybrid"};\n\t\tLeft.HSplitTop(32.0f, &Button, &Left);\n\t\tif(DoButton_Menu(&s_DummyMode, apDummyModes[g_Config.m_ClAvoidDummyMode], 0, &Button))\n\t\t\tg_Config.m_ClAvoidDummyMode=(g_Config.m_ClAvoidDummyMode+1)%4;\n\t\tLeft.HSplitTop(22.0f,&Button,&Left);\n\t\tUi()->DoLabel(&Button,"Shared whitelist (exact names)",12.0f,TEXTALIGN_ML);\n\t\tLeft.HSplitTop(26.0f,&Button,&Left);\n\t\tstatic CLineInput s_Whitelist(g_Config.m_ClAvoidDummyWhitelist,sizeof(g_Config.m_ClAvoidDummyWhitelist));\n\t\tUi()->DoEditBox(&s_Whitelist,&Button,12.0f);\n'
    for name, low, high, title in [('DummyFollow',100,700,'Follow distance'),('DummyRange',200,2000,'Target range'),('DummyHorizon',6,50,'Guardian ticks'),('DummyBudget',500,6000,'Search budget (us)')]:
        menu += f'\t\tRight.HSplitTop(32.0f, &Button, &Right);\n\t\tUi()->DoScrollbarOption(&g_Config.m_ClAvoid{name}, &g_Config.m_ClAvoid{name}, &Button, "{title}", {low}, {high});\n'
    menu += '\t\tstatic CButtonContainer s_Power;\n\t\tconst char *apPower[]={"Combat: Normal","Combat: Strong","Combat: Extreme"};\n\t\tLeft.HSplitTop(30.0f,&Button,&Left);\n\t\tif(DoButton_Menu(&s_Power,apPower[g_Config.m_ClAvoidDummyPower],0,&Button))\n\t\t\tg_Config.m_ClAvoidDummyPower=(g_Config.m_ClAvoidDummyPower+1)%3;\n'
    for name, title in [('DummyCombatPredict','Combat Prediction'),('DummyFreezeIntel','Freeze Intelligence'),('DummyCombo','Combo Engine'),('DummyCounter','Counter Intelligence'),('DummyNavigation','Local Navigation'),('DummyLearning','Session Learning'),('DummyAdaptive','Adaptive Performance')]:
        menu += f'\t\tCheck(Left, g_Config.m_ClAvoid{name}, "{title}");\n'
    for name, low, high, title in [('DummyAggression',0,100,'Aggression %'),('DummyCombatHorizon',6,100,'Combat ticks')]:
        menu += f'\t\tRight.HSplitTop(32.0f, &Button, &Right);\n\t\tUi()->DoScrollbarOption(&g_Config.m_ClAvoid{name}, &g_Config.m_ClAvoid{name}, &Button, "{title}", {low}, {high});\n'
    menu += '\t}\n'
    menu += '\telse if(s_Page == 8)\n\t{\n\t\tCheck(Left, g_Config.m_ClAvoidAirHoldRehook, "Auto Rehook");\n\t\tCheck(Left, g_Config.m_ClAvoidAirHoldClimb, "Auto Climb");\n\t\tRight.HSplitTop(32.0f, &Button, &Right);\n\t\tUi()->DoScrollbarOption(&g_Config.m_ClAvoidAirHoldTolerance, &g_Config.m_ClAvoidAirHoldTolerance, &Button, "Position tolerance", 1, 32);\n\t\tRight.HSplitTop(32.0f, &Button, &Right);\n\t\tUi()->DoScrollbarOption(&g_Config.m_ClAvoidAirHoldMoveSpeed, &g_Config.m_ClAvoidAirHoldMoveSpeed, &Button, "Glide speed", 2, 10);\n\t\tLeft.HSplitTop(26.0f, &Button, &Left);\n\t\tUi()->DoLabel(&Button, "Use HOLD button in game", 12.0f, TEXTALIGN_ML);\n\t}\n'
    menu += '\telse if(s_Page == 9)\n\t{\n\t\tCheck(Left, g_Config.m_ClAvoidDummyAutoRescue, "Aggressive Auto Rescue");\n\t\tCheck(Left, g_Config.m_ClAvoidDummySelfDefense, "Advanced Self Defense");\n\t\tCheck(Left, g_Config.m_ClAvoidDummyPredictRescue, "Predictive Rescue");\n\t}\n'
    changes[mc] += menu + '}\n'
    tp = 'src/game/client/components/touch_controls.cpp'
    command = 'toggle cl_avoid 0 1'
    anchor = 'CTouchControls::CButtonLabel CTouchControls::CBindTouchButtonBehavior::GetLabel() const\n{'
    replace(tp, anchor, anchor + '''
	if(m_Command == "toggle cl_avoid 0 1")
		return {CButtonLabel::EType::PLAIN, g_Config.m_ClAvoid ? "Avoid ON" : "Avoid OFF"};''')
    anchor = 'void CTouchControls::CBindTouchButtonBehavior::OnUpdate()\n{'
    replace(tp, anchor, anchor + f'\n	if(m_Command == "{command}")\n		return;')
    # Identify the command, not the translated text or a user's custom label.
    th = tp[:-3] + 'h'
    anchor = 'virtual CButtonLabel GetLabel() const = 0;'
    replace(th, anchor, anchor + '\n		virtual bool IsAvoid() const { return false; }')
    anchor = 'class CBindTouchButtonBehavior : public CTouchButtonBehavior\n	{'
    replace(th, anchor, anchor + '\n		bool IsAvoid() const override { return m_Command == "toggle cl_avoid 0 1"; }')
    anchor = 'if(!Selected.value_or(true))\n		ButtonColor = m_pTouchControls->m_BackgroundColorInactive;'
    replace(tp, anchor, anchor + '''
	if(m_pBehavior->IsAvoid() && !m_pTouchControls->m_EditingActive)
	{
		const float Alpha = g_Config.m_ClAvoidButtonOpacity * 0.01f;
		ButtonColor = g_Config.m_ClAvoid ? ColorRGBA(0.04f, 0.53f, 0.37f, Alpha) : ColorRGBA(0.12f, 0.16f, 0.22f, Alpha);
	}''')
