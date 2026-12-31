"""Obsidian UI: native settings renderer, reference and exact bind registry."""
import json
import os
from pathlib import Path

# Every integer setting is drawn from settings.py, never copied with a second
# default/range. A separate catalog gives each setting a practical explanation.
PAGES = [
    ('Overview', 'Обзор'), ('Actions', 'Действия'), ('Defense', 'Защита'),
    ('Precision', 'Точность'), ('Hook', 'Крюк'), ('Combat', 'Бой'),
    ('Dummy AI', 'Боты'), ('Team', 'Команда'), ('Air Hold', 'Полёт'),
    ('Guide', 'Справочник'), ('Binds', 'Бинды'), ('System', 'Система')]
DETAIL = {
'': ('Master switch for predictive protection. Only permitted training servers.', 'Главный переключатель прогнозируемой защиты. Только разрешённые тренировочные серверы.'),
'Mode': ('Soft uses fewer trials; Strong and Custom permit more. Adaptive balances pressure and frame time.', 'Soft экономит расчёты; Strong и Custom расширяют поиск. Adaptive учитывает угрозу и время кадра.'),
'Prediction': ('Maximum manual prediction length in game ticks; Auto Prediction may choose a different length.', 'Ручная глубина прогноза в тиках; автоматический режим может выбирать другую.'),
'Sensitivity': ('Higher values lower the cost of changing input and can react earlier.', 'Большие значения снижают штраф за изменение ввода и ускоряют реакцию.'),
'SafetyMargin': ('Tile clearance ranking; proximity alone does not force a correction.', 'Запас до опасных плиток при оценке; близость сама по себе не запускает коррекцию.'),
'ReactionThreshold': ('Baseline reaction window in ticks, modified by mode and threats.', 'Базовое окно реакции в тиках с поправкой на режим и угрозы.'),
'SimulationBudget': ('Upper limit on completed or attempted world rollouts per decision.', 'Верхний предел пробных симуляций мира на решение.'),
'BudgetUs': ('Upper time budget in microseconds; shared CPU accounting can reduce it.', 'Лимит времени в микросекундах; общий бюджет может его уменьшить.'),
'ButtonOpacity': ('Opacity of the in-game Avoid touch button, not the menu.', 'Прозрачность игровой кнопки Avoid, не самого меню.'),
'AutoPrediction': ('Adapts prediction depth to speed, threats, hook state and frame time.', 'Подбирает глубину прогноза по скорости, угрозам, крюку и времени кадра.'),
'AutoMove': ('Allows horizontal steering corrections in verified plans.', 'Разрешает коррекции горизонтального движения в проверенных планах.'),
'AutoBrake': ('Allows counter-movement to reduce drift; independent of Auto Move.', 'Разрешает контрдвижение для торможения, независимо от Auto Move.'),
'AutoJump': ('Allows automatic jump input in protective plans.', 'Разрешает автоматический прыжок в защитных планах.'),
'SmartDoubleJump': ('Adds timed second-jump candidates; requires Auto Jump.', 'Добавляет варианты второго прыжка; требует Auto Jump.'),
'AutoHook': ('Allows hook actions in protective plans.', 'Разрешает действия крюком в защитных планах.'),
'SmartHook': ('Enables additional hook action combinations during search.', 'Добавляет комбинации действий крюком при поиске.'),
'AutoAim': ('Allows automatic hook direction changes; manual weapon fire has priority.', 'Разрешает менять направление крюка; ручная стрельба имеет приоритет.'),
'SmartHookRelease': ('Allows releasing a hook when a verified alternative is better.', 'Разрешает отпустить крюк, когда проверенная альтернатива лучше.'),
'MomentumControl': ('Ranks trajectories using velocity and stopping-distance risk.', 'Учитывает скорость и тормозной путь при оценке траектории.'),
'PingCompensation': ('Uses bounded predicted lead; does not eliminate network latency.', 'Учитывает ограниченное опережение предсказания, но не устраняет сетевую задержку.'),
'EmergencyEscape': ('Enables urgent escape candidates and bounded search expansion.', 'Включает аварийные варианты спасения и расширение поиска.'),
'PrecisionEdge': ('Allows verified edge stops near a freeze boundary.', 'Разрешает проверенную остановку у границы фриза.'),
'AntiPull': ('Models incoming hook pull and release alternatives.', 'Учитывает затягивание чужим крюком и варианты отпускания.'),
'MultiPullDefense': ('Adds alternatives for multiple incoming hooks; requires Anti Pull.', 'Добавляет варианты нескольких чужих крюков; требует Anti Pull.'),
'AntiHammer': ('Models nearby hammer impacts and associated protective actions.', 'Учитывает удары ближайших игроков молотом и защитные действия.'),
'AntiPush': ('Counters external horizontal shoves and held input at a literal freeze edge. Changes only steering; manual jump, hook, fire and aim remain available. Release or move away to end the edge correction.', 'Компенсирует внешний толчок и движение вплотную к фризу. Меняет только направление; прыжок, крюк, удар и прицел остаются доступны. Отпусти движение или иди от фриза для выхода.'),
'AntiFall': ('Enables fall-related protection in the hazard filter.', 'Включает защиту при падении в фильтре опасностей.'),
'AntiFly': ('Enables flight-related protection in the hazard filter.', 'Включает защиту при полёте в фильтре опасностей.'),
'AntiFreeze': ('Enables protection from normal freeze tiles.', 'Включает защиту от обычного фриза.'),
'AntiDeepFreeze': ('Enables protection from deep freeze.', 'Включает защиту от глубокого фриза.'),
'AntiLiveFreeze': ('Enables protection from live freeze.', 'Включает защиту от живого фриза.'),
'AntiDeath': ('Enables protection from death tiles and clipping.', 'Включает защиту от смертельных плиток и выхода за пределы.'),
'AntiSpeedup': ('Accounts for acceleration-tile related danger.', 'Учитывает опасность ускоряющих плиток.'),
'AntiDrag': ('Adds responses to sustained incoming pull; requires Anti Pull.', 'Добавляет реакции на длительное затягивание; требует Anti Pull.'),
'AntiCombo': ('Adds multiple hammer-impact scenarios; requires Anti Hammer.', 'Добавляет сценарии серии ударов; требует Anti Hammer.'),
'AntiBounce': ('Adds airborne contact momentum penalties.', 'Учитывает риск отскока после контакта в воздухе.'),
'DrawPrediction': ('Shows predicted and selected trajectories on the map.', 'Показывает прогнозируемую и выбранную траектории на карте.'),
'PerformanceHud': ('Shows status and measured planning time in the HUD.', 'Показывает состояние и измеренное время расчёта в HUD.'),
'PositionHold': ('Tracks a quiet position for protective precision corrections.', 'Запоминает спокойную позицию для точных защитных коррекций.'),
'MicroBrake': ('Enables short braking alternatives in precision mode.', 'Включает короткие варианты торможения в режиме точности.'),
'AntiDrift': ('Adds corrections for unwanted horizontal movement with neutral input.', 'Добавляет коррекции нежелательного горизонтального движения без ввода.'),
'AntiOvershoot': ('Penalizes moving past the intended precision stopping point.', 'Штрафует перелёт заданной точки остановки.'),
'MicroCounter': ('Enables short counter-movement candidates.', 'Включает короткие варианты встречного движения.'),
'AutoReturn': ('Attempts verified return after incoming pull; canceled by manual action.', 'Пытается вернуться после затягивания; ручное действие отменяет возврат.'),
'EdgeDistance': ('Desired distance from a freeze edge in map units, not a guarantee.', 'Желаемый отступ от края фриза в единицах карты, без гарантии.'),
'HoldStrength': ('Weight of position-holding preference in the planner.', 'Вес предпочтения удержания позиции при выборе плана.'),
'MaxRetreat': ('Preferred maximum retreat in precision scoring; safety can override.', 'Предпочтительный отход в режиме точности; безопасность важнее.'),
'HookLock': ('Penalizes releasing a useful terrain hook.', 'Штрафует отпускание полезного крюка за поверхность.'),
'SmartRehook': ('Allows timed release and rethrow candidates.', 'Разрешает варианты отпускания и повторного броска по времени.'),
'HookBrake': ('Enables hook-related braking candidates.', 'Включает варианты торможения крюком.'),
'AntiSwing': ('Accounts for pendulum movement while attached to terrain.', 'Учитывает раскачивание на крюке за поверхность.'),
'AntiCeiling': ('Adds early response to upward ceiling danger.', 'Добавляет раннюю реакцию на опасность при подъёме к потолку.'),
'AntiCeilingHook': ('Adds protection for a rising hook trajectory.', 'Добавляет защиту при подъёме с помощью крюка.'),
'HookReserve': ('Discourages unnecessary automatic hooks.', 'Снижает предпочтение ненужных автоматических крюков.'),
'CounterHook': ('Enables counter-hook candidates under pressure.', 'Включает варианты встречного крюка при угрозе.'),
'EmergencyHook': ('Enables urgent hook alternatives.', 'Включает аварийные варианты крюка.'),
'HookPrediction': ('Displays or evaluates hook trajectories according to the existing planner.', 'Учитывает траектории крюка согласно действующему планировщику.'),
'ManualHookPriority': ('Preserves a manually held hook attached to another player; terrain hooks are unchanged.', 'Сохраняет удерживаемый вручную крюк за другого игрока; поверхности не затрагивает.'),
'HookAccuracy': ('Number of candidate hook rays, not guaranteed accepted anchors.', 'Число лучей поиска крюка, не гарантированное число зацепов.'),
'HookBudget': ('Time limit for anchor search in microseconds.', 'Лимит поиска точек зацепа в микросекундах.'),
'HookStability': ('Penalty for changing an existing hook plan.', 'Штраф за изменение существующего плана крюка.'),
'ReleaseSensitivity': ('Changes the preference for hook release and reaction timing.', 'Меняет предпочтение отпускания крюка и время реакции.'),
'RehookSensitivity': ('Changes preference for rethrow timing.', 'Меняет предпочтение времени повторного броска.'),
'HookSafetyMargin': ('Clearance margin for hook and swing risk.', 'Запас безопасности крюка и раскачивания.'),
'HookCandidates': ('Maximum candidate anchors considered by search.', 'Максимальное число рассматриваемых точек зацепа.'),
'AutoHammer': ('Manual hammer includes allies. Ignore Frozen still protects frozen tees.', 'Вручную бьёт и союзников. Ignore Frozen защищает замороженных.'),
'IgnoreFrozen': ('Rejects a swing overlapping a known frozen player.', 'Отклоняет удар, задевающий известного замороженного игрока.'),
'HookAim': ('Assists a manual hook press, including allies and own dummies.', 'При ручном нажатии наводится и на союзников, включая своих dummy.'),
'HookAimFov': ('Total aim cone in degrees; only targets inside it are considered.', 'Полный угол конуса прицела; цели вне него не рассматриваются.'),
'HookAimPredict': ('Predicts short target motion using known velocity and map collision.', 'Кратко прогнозирует движение цели по скорости и столкновениям с картой.'),
'HookAimDraw': ('Displays the aim cone in the game.', 'Показывает конус прицеливания в игре.'),
'DummyMode': ('Off / Aggressive / Guardian / Hybrid; independent of camera selection. Requires a connected dummy.', 'Off / Aggressive / Guardian / Hybrid; независимо от выбора камеры. Нужен подключённый dummy.'),
'MainMode': ('Session-only full control of the main character: 0 Off, 1 Aggressive, 2 Hybrid. Manual gameplay input does not turn it off. Stop via Legion Stop.', 'Полное управление основным персонажем на время сессии: 0 Off, 1 Aggressive, 2 Hybrid. Ручной ввод не выключает ИИ. Остановка через Legion Stop.'),
'FollowMain': ('Optional dummy escort: return to the main character when far away or idle. Rescue takes priority.', 'Дополнительное сопровождение: dummy возвращается к основному персонажу на большой дистанции или без задачи. Спасение имеет приоритет.'),
'DummyFollow': ('Desired Guardian distance from owner, in map units.', 'Желаемая дистанция Guardian от владельца в единицах карты.'),
'DummyRange': ('Maximum target selection range in map units.', 'Максимальная дистанция выбора цели в единицах карты.'),
'DummyHorizon': ('Requested Guardian prediction depth, capped by power and CPU budget.', 'Запрошенная глубина Guardian, ограниченная мощностью и бюджетом.'),
'DummyBudget': ('Requested dummy planning time; shared and adaptive caps still apply.', 'Запрошенное время расчёта dummy; действуют общие и адаптивные лимиты.'),
'DummyPower': ('Normal / Strong / Extreme search presets, not guaranteed compute depth.', 'Профили поиска Normal / Strong / Extreme, без гарантии глубины.'),
'MultiThreat': ('Aggressive: rank simultaneous threats and anticipate crossfire for all slots.', 'Aggressive: учитывать одновременные атаки с разных сторон для всех слотов.'),
'DummyAggression': ('Weight of progress toward the combat objective in training.', 'Вес прогресса к боевой цели в тренировке.'),
'DummyCombatHorizon': ('Requested combat prediction depth; actual depth can be lower.', 'Запрошенная глубина боевого прогноза; фактическая может быть меньше.'),
'DummyCombatPredict': ('Evaluates alternative opponent responses in isolated physics.', 'Проверяет альтернативные реакции противника в копии физики.'),
'DummyFreezeIntel': ('Uses freeze proximity and outcomes when evaluating combat plans.', 'Учитывает близость фриза и результаты при оценке боевых планов.'),
'DummyCombo': ('Enables multi-stage action plans and beam expansion.', 'Включает многоступенчатые планы и расширение поиска.'),
'DummyCounter': ('Adds counter-response hypotheses.', 'Добавляет гипотезы ответного действия.'),
'DummyNavigation': ('Uses local geometric waypoints, not global pathfinding.', 'Использует локальные путевые точки, не глобальный поиск пути.'),
'DummyLearning': ('Adapts session heuristics from observed outcomes; resets with session.', 'Адаптирует эвристики по результатам сессии; сбрасывается с сессией.'),
'DummyAdaptive': ('Adjusts planning time and depth to frame load.', 'Подбирает время и глубину расчёта по нагрузке кадра.'),
'PrecisionBalance': ('Balance above a frozen tee with steering and verified terrain hooks. Manual controls take priority.', 'Баланс на голове замороженного игрока с проверкой движения и зацепов за карту. Ручной ввод в приоритете.'),
'AirHold': ('Remembers height and uses terrain hooks for glide. Requires a usable anchor.', 'Запоминает высоту и использует крюки за поверхности. Нужен доступный зацеп.'),
'AirHoldTolerance': ('Allowed height/position error used in plan scoring.', 'Допустимая ошибка высоты и позиции при оценке плана.'),
'AirHoldRehook': ('Allows terrain hook rethrow during Hold.', 'Разрешает повторный бросок крюка при HOLD.'),
'AirHoldClimb': ('Looks for a higher reachable corridor above a local obstruction.', 'Ищет более высокий свободный коридор над препятствием.'),
'AirHoldMoveSpeed': ('Horizontal glide speed target; actual speed depends on physics.', 'Целевая скорость горизонтального перемещения; зависит от физики.'),
'DummyAutoRescue': ('Allows Aggressive to interrupt training for ally rescue.', 'Разрешает Aggressive прерывать тренировку ради спасения союзника.'),
'DummySelfDefense': ('Adds own-risk checks and urgent defensive candidates.', 'Добавляет проверки собственной опасности и срочные защитные варианты.'),
'DummyPredictRescue': ('Considers short predicted ally motion toward a hazard.', 'Учитывает краткий прогноз движения союзника к опасности.'),
}
def command(name, label):
    return 'cl_avoid' + ('_' + label(name).lower().replace(' ', '_') if name else '')
# Preserve command names, config defaults, saved profiles and legacy page IDs.
# Internal algorithm switches are still accessible in Expert and via console.
def page(name):
    if name in ('', 'Mode', 'Prediction', 'Sensitivity', 'SafetyMargin', 'ReactionThreshold',
                'ManualHookPriority', 'AntiPush', 'EdgeDistance', 'HoldStrength', 'MaxRetreat',
                'HookAccuracy', 'HookStability', 'ReleaseSensitivity', 'RehookSensitivity', 'HookSafetyMargin'):
        return 0
    if name in ('SimulationBudget', 'BudgetUs', 'HookBudget', 'HookCandidates',
                'ButtonOpacity', 'DrawPrediction', 'PerformanceHud'):
        return 11
    if name in ('MainMode','FollowMain','FormationSpacing','DummyMode','DummyFollow','DummyRange',
                'DummyHorizon','DummyBudget','DummyPower','DummyAggression','DummyCombatHorizon',
                'MultiThreat','DummyAutoRescue','DummyPredictRescue'):
        return 12
    if name.startswith('AirHold') or name=='PrecisionBalance': return 8
    if name=='HookAimPredict': return 1
    if name.startswith('HookAim') or name in ('AutoHammer','IgnoreFrozen'): return 5
    return 1
def q(s): return json.dumps(s, ensure_ascii=False)
def bind_rows(options,label):
    data = {n:(lo,hi) for n,d,lo,hi,t in options}
    rows = [('Avoid','',1),('HOLD','AirHold',1),('Aggressive','DummyMode',1),('Guardian','DummyMode',2),('Hybrid','DummyMode',3)]
    rows += [('Main Aggressive','MainMode',1),('Main Hybrid','MainMode',2)]
    rows += [(label(n),n,1) for n in ('AutoHammer','IgnoreFrozen','HookAim','ManualHookPriority','DummyAutoRescue','PerformanceHud','DrawPrediction')]
    used={n for _,n,_ in rows}
    rows += [(label(n),n,1) for n,d,lo,hi,t in options if lo==0 and hi==1 and n not in used]
    for title,n,value in rows:
        assert data[n][0]==0 and value<=data[n][1]
    return rows
def legion_options():
    for slot in range(4):
        yield (slot,'Rescue','rescue',1,0,1,'Allow rescue assignment to this AI.','Разрешить назначение задач спасения этому ИИ.')
        if slot>=2:
            yield (slot,'Mode','mode',0,0,3,'Off / Aggressive / Guardian / Hybrid. Off is manual when selected.','Off / Aggressive / Guardian / Hybrid. Off — ручное управление при выборе.')
            yield (slot,'Follow','follow',0,0,1,'Return to main when idle or outside escort range.','Возвращаться к основному при отсутствии задачи или превышении дистанции.')
            yield (slot,'Distance','distance',300,100,700,'Desired escort distance in map units.','Дистанция сопровождения в единицах карты.')

def legion_commands():
    for slot in range(4):
        yield (f'Select slot {slot}',f'legion_select {slot}')
    yield ('Connect dummy 1','dummy_connect')
    yield ('Disconnect dummy 1','dummy_disconnect')
    for slot in range(2,4):
        yield (f'Connect dummy {slot}',f'legion_connect {slot}')
        yield (f'Disconnect dummy {slot}',f'legion_disconnect {slot}')

# Only the settings carried by the OBSIDIAN1 format may be installed.
# Never turn on a slot, replace user profile slots or run commands from text.
PROFILE_EXCLUDED = {'', 'AirHold', 'DummyMode', 'MainMode', 'FollowMain', 'FormationSpacing'}

def startup_profile(options, label):
    raw = Path(__file__).with_name('obsidian_startup.txt').read_text(encoding='utf-8').strip()
    fields = raw.split(';')
    if len(raw) > 1950 or fields[0] != 'OBSIDIAN1' or fields[-1] != '':
        raise ValueError('Invalid bundled OBSIDIAN1 profile')
    schema = {command(n, label)[9:]: (n, lo, hi) for n, _, lo, hi, _ in options
              if n not in PROFILE_EXCLUDED}
    assignments = []
    for field in fields[1:-1]:
        key, _, value = field.partition('=')
        if key not in schema or not 1 <= len(value) <= 8 or not value.isascii() or not value.isdecimal():
            raise ValueError(f'Invalid or duplicate profile option: {key}')
        name, lo, hi = schema.pop(key)
        if not lo <= int(value) <= hi:
            raise ValueError(f'Out of range profile option: {key}')
        assignments.append(f'\t\tg_Config.m_ClAvoid{name} = {int(value)};')
    if schema:
        raise ValueError(f'Missing profile options: {sorted(schema)}')
    return raw, '\n'.join(assignments)

def install_menu(replace,changes,mc,options,label):
    assert set(DETAIL)=={n for n,*_ in options}, (set(DETAIL)^{n for n,*_ in options})
    assert len({command(n,label) for n,*_ in options})==len(options)
    assert {page(n) for n,*_ in options} <= {0,1,5,8,11,12}
    assert all(page(n)==1 for n in ('AutoJump','SmartDoubleJump','AntiFreeze','AntiDeepFreeze','AntiLiveFreeze','AntiDeath','DummyFreezeIntel','DummyCombo','DummyLearning'))
    # Native config serialization uses a 2048-byte line buffer.
    assert 10 + sum(len(command(n,label)[9:])+len(str(hi))+2 for n,d,lo,hi,t in options if n not in PROFILE_EXCLUDED) < 1950
    cfg='src/engine/shared/config_variables.h'
    anchor='MACRO_CONFIG_STR(ClAvoidDummyWhitelist, cl_avoid_dummy_whitelist, 256, "", CFGFLAG_CLIENT, "Shared ally exact names separated by commas")'
    profile, assignments = startup_profile(options, label)
    # Migrate after the saved config, before explicit autoexec / CLI overrides.
    # Keep the stock defaults for factory reset and the offline test matrix.
    start = '\t// execute autoexec file'
    replace('src/engine/client/client.cpp', start,
            '\t// Install the bundled Obsidian profile once per saved configuration.\n'
            '\tif(g_Config.m_ClObsidianPresetRevision < 1)\n\t{\n' + assignments +
            '\n\t\tg_Config.m_ClObsidianPresetRevision = 1;\n\t}\n\n' + start)
    extra=[
      'MACRO_CONFIG_INT(ClObsidianPresetRevision, cl_obsidian_preset_revision, 0, 0, 0, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Last installed Obsidian preset revision")',
      'MACRO_CONFIG_INT(ClObsidianPage, cl_obsidian_page, 0, 0, 12, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Obsidian last page")',
      'MACRO_CONFIG_INT(ClObsidianAccent, cl_obsidian_accent, 0, 0, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Obsidian accent")',
      'MACRO_CONFIG_INT(ClObsidianOpacity, cl_obsidian_opacity, 96, 65, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Obsidian opacity")',
      'MACRO_CONFIG_INT(ClObsidianCompact, cl_obsidian_compact, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Obsidian compact layout")',
      'MACRO_CONFIG_INT(ClObsidianRussian, cl_obsidian_russian, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Obsidian Russian guide")',
      'MACRO_CONFIG_INT(ClObsidianTouchOpacity, cl_obsidian_touch_opacity, 80, 10, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Obsidian touch button opacity")',
      'MACRO_CONFIG_INT(ClObsidianHudScale, cl_obsidian_hud_scale, 100, 75, 150, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Obsidian HUD scale")',
      'MACRO_CONFIG_STR(ClObsidianFavorites, cl_obsidian_favorites, 2000, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Obsidian favorite setting IDs")',
      'MACRO_CONFIG_STR(ClObsidianProfile1, cl_obsidian_profile1, 2000, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Obsidian profile one")',
      'MACRO_CONFIG_STR(ClObsidianProfile2, cl_obsidian_profile2, 2000, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Obsidian profile two")']
    replace(cfg,anchor,anchor+'\n'+'\n'.join(extra))
    replace(mc,'#include "menus.h"','#include "menus.h"\n#include <game/client/ui_scrollregion.h>\n#include <game/client/lineinput.h>\n#include <game/client/components/key_binder.h>\n#include <game/client/components/touch_controls.h>\n#include <game/client/components/binds.h>\n#include <engine/client.h>\n#include <engine/input.h>\n#include <engine/font_icons.h>\n#include <engine/textrender.h>\n#include <game/version.h>\n#include <algorithm>\n#include <array>\n#include <cstdlib>\n#include <string>')
    rows=[]
    for n,d,lo,hi,t in options:
        en,ru=DETAIL[n]
        title='Multi-Threat AI' if n=='MultiThreat' else 'Avoid Protection' if not n else 'Manual Hook Priority (Players)' if n=='ManualHookPriority' else t if (hi>1 and n not in ('Mode','DummyMode','DummyPower','MainMode')) else label(n)
        rows.append('{'+', '.join([q(title),q(command(n,label)),q(en),q(ru),'&g_Config.m_ClAvoid'+n,str(d),str(lo),str(hi),str(page(n)),'false' if n in PROFILE_EXCLUDED else 'true'])+'}')
    for slot,key,cmd,d,lo,hi,en,ru in legion_options():
        rows.append('{'+', '.join([q(f'Slot {slot} {key}'),q(f'cl_legion_{cmd}_{slot}'),q(en),q(ru),f'&g_Config.m_ClLegion{key}{slot}',str(d),str(lo),str(hi),'12','false'])+'}')
    binds=[]
    for title,n,value in bind_rows(options,label):
        binds.append('{'+', '.join([q(title),q('toggle '+command(n,label)+' 0 '+str(value)),'&g_Config.m_ClAvoid'+n,str(value)])+'}')
    binds.insert(5,'{"Dummy cycle", "avoid_dummy_cycle", &g_Config.m_ClAvoidDummyMode, -1}')
    binds.insert(6,'{"Legion STOP", "legion_stop", &g_Config.m_ClAvoidMainMode, -2}')
    for slot,key,cmd,d,lo,hi,en,ru in legion_options():
        for value in (range(1,hi+1) if key=='Mode' else [1] if hi==1 else []):
            suffix=['Off','Aggressive','Guardian','Hybrid'][value] if key=='Mode' else key
            binds.append('{'+', '.join([q(f'Slot {slot} {suffix}'),q(f'toggle cl_legion_{cmd}_{slot} 0 {value}'),f'&g_Config.m_ClLegion{key}{slot}',str(value)])+'}')
    for title,cmd in legion_commands():
        binds.append('{'+', '.join([q(title),q(cmd),'nullptr','-3'])+'}')
    template=Path(__file__).with_name('obsidian_menu.inc').read_text(encoding='utf-8')
    build=os.environ.get('GITHUB_RUN_NUMBER','local')
    if not build.isdigit(): build='local'
    changes[mc]+='\n'+template.replace('@STARTUP_PROFILE@',q(profile)).replace('@ROWS@',',\n\t\t'.join(rows)).replace('@BINDS@',',\n\t\t'.join(binds)).replace('@BUILD@',build)
def install_controls(replace,changes,get):
    cc='src/game/client/components/controls.cpp'
    anchor='void CControls::OnConsoleInit()\n{'
    replace(cc,anchor,anchor+'\n\tConsole()->Register("avoid_dummy_cycle", "", CFGFLAG_CLIENT, [](IConsole::IResult *, void *) { g_Config.m_ClAvoidDummyMode=(g_Config.m_ClAvoidDummyMode+1)%4; }, nullptr, "Cycle Dummy AI modes");')
    tp='src/game/client/components/touch_controls.cpp'
    th=tp[:-3]+'h'
    replace(th,'CTouchButton *NewButton();','CTouchButton *NewButton();\n\tint ObsidianTouchCount(const char *pCommand) const;\n\tbool ObsidianTouchRead(const char *pCommand, char *pLabel, size_t LabelSize, CUnitRect &Rect, int &Style, int &Opacity) const;\n\tbool ObsidianTouchChange(const char *pCommand, const char *pLabel, CUnitRect Rect, int Style, int Opacity, bool Remove);')
    replace(th,'virtual bool IsAirHold() const { return false; }','virtual bool IsAirHold() const { return false; }\n\t\tvirtual int ObsidianState() const { return -1; }')
    replace(th,'bool IsAirHold() const override { return m_Command == "toggle cl_avoid_air_hold 0 1"; }','bool IsAirHold() const override { return m_Command == "toggle cl_avoid_air_hold 0 1"; }\n\t\tint ObsidianState() const override;')
    replace(th,'int m_BackgroundCorners; // only used with EButtonShape::RECT','int m_BackgroundCorners; // only used with EButtonShape::RECT\n\t\tint m_ObsidianStyle = -1;\n\t\tint m_ObsidianOpacity = 80;')
    replace(th,'const char *GetCommand() const { return m_Command.c_str(); }','const char *GetCommand() const { return m_Command.c_str(); }\n\t\tconst char *ObsidianStoredLabel() const { return m_Label.c_str(); }')
    replace(tp,'m_Shape(Other.m_Shape),','m_Shape(Other.m_Shape),\n\tm_ObsidianStyle(Other.m_ObsidianStyle),\n\tm_ObsidianOpacity(Other.m_ObsidianOpacity),')
    replace(tp,'m_Shape = Other.m_Shape;','m_Shape = Other.m_Shape;\n\tm_ObsidianStyle=Other.m_ObsidianStyle;\n\tm_ObsidianOpacity=Other.m_ObsidianOpacity;')
    replace(tp,'\tpWriter->WriteAttribute("behavior");\n\tpWriter->BeginObject();\n\tm_pBehavior->WriteToConfiguration(pWriter);','\tif(m_ObsidianStyle>=0)\n\t{\n\t\tpWriter->WriteAttribute("obsidian-color");\n\t\tpWriter->WriteIntValue(m_ObsidianStyle);\n\t\tpWriter->WriteAttribute("obsidian-opacity");\n\t\tpWriter->WriteIntValue(m_ObsidianOpacity);\n\t}\n\tpWriter->WriteAttribute("behavior");\n\tpWriter->BeginObject();\n\tm_pBehavior->WriteToConfiguration(pWriter);')
    replace(tp,'\tButton.m_pBehavior = std::move(pParsedBehavior);\n\treturn Button;','\tButton.m_pBehavior = std::move(pParsedBehavior);\n\tconst auto &Style=ButtonObject["obsidian-color"];\n\tconst auto &Opacity=ButtonObject["obsidian-opacity"];\n\tif(Style.type==json_integer && in_range<json_int_t>(Style.u.integer,0,3) && Opacity.type==json_integer && in_range<json_int_t>(Opacity.u.integer,10,100))\n\t{Button.m_ObsidianStyle=(int)Style.u.integer;Button.m_ObsidianOpacity=(int)Opacity.u.integer;}\n\treturn Button;')
    # Only the generated exact commands are nonrepeating and stateful.
    # Extract the already-generated metadata from config macros, avoiding a second registry.
    import re
    cfg=get('src/engine/shared/config_variables.h')
    cases=[]
    exact=[]
    for name,cmd,lo,hi in re.findall(r'MACRO_CONFIG_INT\(ClAvoid(\w*), (cl_avoid\w*), -?\d+, (\d+), (\d+),',cfg):
        if lo=='0' and hi=='1':
            cases.append(f'\tif(m_Command == "toggle {cmd} 0 1")return g_Config.m_ClAvoid{name};')
            exact.append('toggle '+cmd+' 0 1')
        elif name in ('DummyMode','MainMode'):
            for v in range(1,int(hi)+1):
                cases.append(f'\tif(m_Command == "toggle {cmd} 0 {v}")return g_Config.m_ClAvoid{name}=={v};')
                exact.append('toggle '+cmd+' 0 '+str(v))
    cases.append('\tif(m_Command == "avoid_dummy_cycle")return g_Config.m_ClAvoidDummyMode!=0;')
    exact.append('avoid_dummy_cycle')
    exact.append('legion_stop')
    cases.append('\tif(m_Command == "legion_stop")return g_Config.m_ClAvoidMainMode!=0 || g_Config.m_ClAvoidDummyMode!=0 || g_Config.m_ClLegionMode2 || g_Config.m_ClLegionMode3;')
    for slot,key,cmd,d,lo,hi,en,ru in legion_options():
        for value in (range(1,hi+1) if key=='Mode' else [1] if hi==1 else []):
            command=f'toggle cl_legion_{cmd}_{slot} 0 {value}'
            exact.append(command)
            cases.append(f'\tif(m_Command == "{command}")return g_Config.m_ClLegion{key}{slot}=={value};')
    for title,cmd in legion_commands():
        exact.append(cmd)
        cases.append(f'\tif(m_Command == "{cmd}")return 0;')
    # Keyboard repeat is blocked only for these exact single commands; custom chains are untouched.
    bp='src/game/client/components/binds.cpp'
    anchor='\t\t\t\tconst std::string BindCopy = m_aapKeyBindings[ActiveBind->m_ModifierMask][ActiveBind->m_Key];\n\t\t\t\tConsole()->ExecuteLineStroked(true, BindCopy.c_str(), IConsole::CLIENT_ID_UNSPECIFIED);'
    replace(bp,anchor,anchor.split('\n')[0]+'\n\t\t\t\tif(!('+' || '.join('BindCopy=='+q(cmd) for cmd in exact)+'))\n\t'+anchor.split('\n')[1])
    changes[tp]+='\nint CTouchControls::CBindTouchButtonBehavior::ObsidianState() const\n{\n'+'\n'.join(cases)+'\n\treturn -1;\n}\n'
    replace(tp,'if(m_Command == "toggle cl_avoid 0 1" || m_Command == "toggle cl_avoid_air_hold 0 1")\n\t\treturn;','if(ObsidianState()>=0)\n\t\treturn;')
    anchor='if(m_pBehavior->IsAirHold() && !m_pTouchControls->m_EditingActive)'
    # Keep the existing Avoid/HOLD color and opacity behavior; apply theme to the new buttons.
    replace(tp,anchor,'''if(m_pBehavior->ObsidianState()>=0 && !m_pTouchControls->m_EditingActive && !m_pBehavior->IsAvoid() && !m_pBehavior->IsAirHold())
	{
		const ColorRGBA aAccent[]={ColorRGBA(0.51f,0.35f,0.86f,1),ColorRGBA(0.20f,0.55f,0.92f,1),ColorRGBA(0.08f,0.68f,0.46f,1),ColorRGBA(0.88f,0.36f,0.22f,1)};
		ButtonColor=m_pBehavior->ObsidianState()?aAccent[std::clamp(g_Config.m_ClObsidianAccent,0,3)]:ColorRGBA(0.09f,0.10f,0.15f,1);
		ButtonColor.a=g_Config.m_ClObsidianTouchOpacity*0.01f;
	}
	'''+anchor)
    # Explicit per-button color/opacity overrides the legacy/default color.
    anchor='\tif(m_pBehavior->IsAvoid() && !m_pTouchControls->m_EditingActive)'
    # Insert after legacy colors by anchoring the switch of Render, not another shape switch.
    anchor='\tif(!Selected.value_or(true))\n\t\tButtonColor = m_pTouchControls->m_BackgroundColorInactive;'
    end='\t\tButtonColor = g_Config.m_ClAvoid ? ColorRGBA(0.04f, 0.53f, 0.37f, Alpha) : ColorRGBA(0.12f, 0.16f, 0.22f, Alpha);\n\t}'
    replace(tp,end,end+'''
	if(m_ObsidianStyle>=0 && m_pBehavior->ObsidianState()>=0 && !m_pTouchControls->m_EditingActive)
	{
		const ColorRGBA aAccent[]={ColorRGBA(0.51f,0.35f,0.86f,1),ColorRGBA(0.20f,0.55f,0.92f,1),ColorRGBA(0.08f,0.68f,0.46f,1),ColorRGBA(0.88f,0.36f,0.22f,1)};
		ButtonColor=m_pBehavior->ObsidianState()?aAccent[std::clamp(m_ObsidianStyle,0,3)]:ColorRGBA(0.09f,0.10f,0.15f,1);
		ButtonColor.a=m_ObsidianOpacity*0.01f;
	}''')
    changes[tp]+=r'''
int CTouchControls::ObsidianTouchCount(const char *pCommand) const
{
	int Count=0;
	for(const auto &Button:m_vTouchButtons)
		if(Button.m_pBehavior && str_comp(Button.m_pBehavior->GetBehaviorType(),"bind")==0 &&
			str_comp(static_cast<const CBindTouchButtonBehavior *>(Button.m_pBehavior.get())->GetCommand(),pCommand)==0)++Count;
	return Count;
}

bool CTouchControls::ObsidianTouchRead(const char *pCommand,char *pLabel,size_t LabelSize,CUnitRect &Rect,int &Style,int &Opacity) const
{
	for(const auto &Button:m_vTouchButtons)
	{
		if(!Button.m_pBehavior || str_comp(Button.m_pBehavior->GetBehaviorType(),"bind")!=0)continue;
		const auto *pBind=static_cast<const CBindTouchButtonBehavior *>(Button.m_pBehavior.get());
		if(str_comp(pBind->GetCommand(),pCommand)!=0)continue;
		str_copy(pLabel,pBind->ObsidianStoredLabel(),LabelSize);Rect=Button.m_UnitRect;
		Style=Button.m_ObsidianStyle;Opacity=Button.m_ObsidianOpacity;return true;
	}
	return false;
}

bool CTouchControls::ObsidianTouchChange(const char *pCommand,const char *pLabel,CUnitRect Rect,int Style,int Opacity,bool Remove)
{
	// Never overwrite an unfinished edit or an existing unrelated layout.
	if(m_UnsavedChanges || m_EditingChanges || IsButtonEditing() || m_EditingActive)return false;
	auto Matches=[&](const CTouchButton &Button){
		return Button.m_pBehavior && str_comp(Button.m_pBehavior->GetBehaviorType(),"bind")==0 &&
			str_comp(static_cast<const CBindTouchButtonBehavior *>(Button.m_pBehavior.get())->GetCommand(),pCommand)==0;
	};
	auto It=std::find_if(m_vTouchButtons.begin(),m_vTouchButtons.end(),Matches);
	if(Remove)
	{
		if(It==m_vTouchButtons.end())return false;
		// Move out the exact button, restore on file-open failure.
		const size_t Index=It-m_vTouchButtons.begin();
		CTouchButton Backup(std::move(*It));
		m_vTouchButtons.erase(It);
		if(!SaveConfigurationToFile())
		{
			m_vTouchButtons.insert(m_vTouchButtons.begin()+Index,std::move(Backup));
			return false;
		}
		return true;
	}
	if(Style<0 || Style>3 || Opacity<10 || Opacity>100 || Rect.m_X<0 || Rect.m_Y<0 || Rect.m_W<BUTTON_SIZE_MINIMUM || Rect.m_H<BUTTON_SIZE_MINIMUM ||
		Rect.m_W>BUTTON_SIZE_MAXIMUM || Rect.m_H>BUTTON_SIZE_MAXIMUM || Rect.m_X+Rect.m_W>BUTTON_SIZE_SCALE || Rect.m_Y+Rect.m_H>BUTTON_SIZE_SCALE)return false;
	for(const auto &Button:m_vTouchButtons)
	{
		if(It!=m_vTouchButtons.end() && &Button==&*It)continue;
		if(Rect.IsOverlap(CalculateHitbox(Button.m_UnitRect,Button.m_Shape)))return false;
	}
	if(It!=m_vTouchButtons.end())
	{
		const auto OldRect=It->m_UnitRect;
		const int OldStyle=It->m_ObsidianStyle,OldOpacity=It->m_ObsidianOpacity;
		auto pOld=std::move(It->m_pBehavior);
		It->m_UnitRect=Rect;It->m_ObsidianStyle=Style;It->m_ObsidianOpacity=Opacity;
		It->m_pBehavior=std::make_unique<CBindTouchButtonBehavior>(pLabel,CButtonLabel::EType::PLAIN,pCommand);
		It->UpdatePointers();It->UpdateScreenFromUnitRect();It->UpdateBackgroundCorners();
		if(SaveConfigurationToFile())return true;
		It->m_UnitRect=OldRect;It->m_ObsidianStyle=OldStyle;It->m_ObsidianOpacity=OldOpacity;It->m_pBehavior=std::move(pOld);
		It->UpdatePointers();It->UpdateScreenFromUnitRect();It->UpdateBackgroundCorners();
		return false;
	}
	auto *pButton=NewButton();
	pButton->m_UnitRect=Rect;pButton->m_ObsidianStyle=Style;pButton->m_ObsidianOpacity=Opacity;
	pButton->m_vVisibilities.emplace_back(EButtonVisibility::INGAME,true);
	pButton->m_pBehavior=std::make_unique<CBindTouchButtonBehavior>(pLabel,CButtonLabel::EType::PLAIN,pCommand);
	pButton->UpdatePointers();pButton->UpdateScreenFromUnitRect();pButton->UpdateBackgroundCorners();
	if(SaveConfigurationToFile())return true;
	m_vTouchButtons.pop_back();
	return false;
}
'''
    # HUD font size only; no input or simulation changes.
    hud='src/game/client/components/hud.cpp'
    for y in (93,100,107,114,121):
        old=f'TextRender()->Text(5.0f,{y}.0f,6.0f,'
        oldsp=f'TextRender()->Text(5.0f, {y}.0f, 6.0f,'
        content=get(hud)
        for token in (old,oldsp):
            if content.count(token)==1:
                replace(hud,token,f'TextRender()->Text(5.0f,93.f+({y}.f-93.f)*g_Config.m_ClObsidianHudScale/100.f,6.0f*g_Config.m_ClObsidianHudScale/100.f,')
                break
