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
    options += [('MainMode', 0, 0, 2, 'Main AI Off Aggressive Hybrid'), ('FollowMain', 0, 0, 1, 'Follow main character')]
    options.append(('PrecisionBalance', 0, 0, 1, 'Precision Balance'))
    options.append(('MultiThreat', 0, 0, 1, 'Multi-Threat AI'))
    config = []
    for slot in range(4):
        for key,cmd,d,lo,hi in [('Rescue','rescue',1,0,1),('Follow','follow',0,0,1),('Distance','distance',300,100,700),('Mode','mode',0,0,3)]:
            if slot<2 and key!='Rescue': continue
            flags='CFGFLAG_CLIENT' if key=='Mode' else 'CFGFLAG_CLIENT | CFGFLAG_SAVE'
            config.append(f'MACRO_CONFIG_INT(ClLegion{key}{slot}, cl_legion_{cmd}_{slot}, {d}, {lo}, {hi}, {flags}, "Legion {key} slot {slot}")')
    for name, default, low, high, desc in options:
        cmd = 'cl_avoid' + ('_' + label(name).lower().replace(' ', '_') if name else '')
        flags = 'CFGFLAG_CLIENT' if name in ('DummyMode','AirHold','MainMode') else 'CFGFLAG_CLIENT | CFGFLAG_SAVE'
        config.append(f'MACRO_CONFIG_INT(ClAvoid{name}, {cmd}, {default}, {low}, {high}, {flags}, "{desc}")')
    config.append('MACRO_CONFIG_STR(ClAvoidDummyWhitelist, cl_avoid_dummy_whitelist, 256, "", CFGFLAG_CLIENT, "Shared ally exact names separated by commas")')
    anchor = 'MACRO_CONFIG_INT(UiSettingsPage, ui_settings_page, 0, 0, 10, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Interface settings page")'
    replace('src/engine/shared/config_variables.h', anchor, anchor.replace('0, 0, 10,','0, 0, 11,') + '\n' + '\n'.join(config))
    import obsidian
    obsidian.install_menu(replace, changes, mc, options, label)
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
