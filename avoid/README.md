# DDNet Avoid Advanced · Android ARM64

Экспериментальный клиент для своего сервера и площадок с разрешённой автоматизацией. По умолчанию Avoid выключен. Для обычной игры оставьте его выключенным.

[Скачать APK в ZIP](https://github.com/nazar0205/ddnetclient/actions/runs/49240862811/artifacts/16729747360) · [v13.5 · сборка №30](https://github.com/nazar0205/ddnetclient/actions/runs/49240862811) · [Результаты, ограничения и история](RESULTS.md)

[Архив сравнения по сценариям](COMPARISON.md) · [Код v13.5](https://github.com/nazar0205/ddnetclient/tree/9d827b752880da0ffb0274f22a0283ddc7287c7b)

Для защиты при ударах в Defense включите Anti Hammer, Anti Combo, Anti Push и Anti Bounce. В Actions оставьте включёнными Auto Move, Auto Brake, Auto Hook, Smart Hook, Auto Aim и Emergency Escape. В части тестов использовался Strong с увеличенным бюджетом.

В Defense включите Anti Pull, Anti Drag и Multi Pull Defense. В Precision включите Position Hold, Micro Counter и Auto Return. Для возврата нужны Auto Move и Auto Brake. После отпускания крюка оставьте управление нейтральным. Движение, прыжок, крюк и выстрел отменяют возврат. Вблизи других игроков, при смене высоты и неопределённом прогнозе возврат может не выполняться.

## Установка с телефона

1. Войдите в GitHub через браузер. Откройте [Actions для avoid-android](https://github.com/nazar0205/ddnetclient/actions?query=branch%3Aavoid-android), выберите успешный запуск **Avoid Android** с нужным SHA.
2. Внизу страницы в разделе **Artifacts** скачайте **ddnet-avoid-android**. Если приложение GitHub не показывает загрузки, откройте страницу в браузере в режиме для компьютера.
3. Распакуйте ZIP через файловый менеджер. В нём должны быть DDNetAvoid.apk, SHA256SUMS, signature.txt, manifest.txt и revision.txt. Сверьте номер сборки и контрольную сумму APK с журналом Actions. Сумма ZIP отличается.
4. Откройте DDNetAvoid.apk. Если Android запросит разрешение на установку из этого файлового менеджера, выдайте его только на время установки. Пакет **org.ddnet.avoid** предназначен для ARM64.
5. Если Android сообщает о конфликте подписи, обновить существующую копию этим файлом нельзя. Сначала сохраните игровые настройки и сенсорную раскладку. Удаление прежней копии может стереть её локальные данные. Официальное приложение DDNet удалять не требуется.

## Управление

В настройках откройте **Avoid**. Начните с **Normal** и **Auto Prediction**. Для диагностики включите **Draw Prediction** и **Performance HUD**. На слабом телефоне начните с **Soft**. Для ручной глубины выключите **Auto Prediction** и задайте от 1 до 50 тиков. Один игровой тик соответствует 20 мс при 50 Гц.

| Раздел | Что меняется |
| --- | --- |
| General | Глубина, чувствительность, запас до препятствия в единицах карты, порог реакции в тиках, лимиты числа симуляций и времени в микросекундах, прозрачность, линии и HUD |
| Actions | Движение, торможение, прыжки, крюк, прицел, отпускание, учёт инерции, задержки и аварийный режим |
| Defense | Типы опасности и дополнительные варианты действий других игроков |
| Precision | Удержание позиции и возврат после затягивания |
| Hook | Поиск точек зацепления, торможение, перезацепление и защита при раскачивании |

Для начала в Actions включите Auto Hook, Smart Hook, Auto Aim и Smart Hook Release. В Hook оставьте 48 лучей, 16 кандидатов и 500 мкс. Поиск точек получает максимум треть общего времени. Для линии крюка включите Hook Prediction и Draw Prediction.

**Soft** проверяет до 12 прогонов за 1,4 мс, **Normal** до 28 за 3,2 мс, **Strong** до 64 за 6,8 мс. **Adaptive** учитывает время кадра, p95 и угрозу. **Custom** использует выставленные бюджеты напрямую. Ползунки бюджета ограничивают все режимы сверху. Для максимального бюджета Strong увеличьте оба лимита. Emergency расширяет поиск в пределах ползунков. Лимит времени проверяется между тиками, поэтому отдельный тяжёлый тик и очистка могут превысить его. Бюджет 1 оставляет только ручной прогноз.

Чем выше Sensitivity, тем раньше допустима реакция и тем меньше штраф за смену управления. React задаёт базовый порог. Margin влияет на оценку конечного положения. Близость стены сама по себе не запускает действие. Auto Brake может дать контрдвижение и при выключенном Auto Move. Для полного отключения изменения направления выключите обе опции. Smart Double Jump требует Auto Jump. При автоматическом наведении учитывается ручная стрельба. Anti Freeze управляет обычным фризом, Anti Deep Freeze, Anti Live Freeze и Anti Death работают отдельно.

**Reset Avoid** восстанавливает значения по умолчанию и выключает бота. Конфигурация сохраняется стандартным механизмом DDNet. Кнопка **Avoid ON/OFF** входит в стандартную сенсорную раскладку. Перемещайте и масштабируйте её в редакторе сенсорного управления DDNet. Удержание не должно повторять команду. Если уже есть своя раскладка, добавьте прямоугольную кнопку типа bind с командой `toggle cl_avoid 0 1` и видимостью `ingame`. Сохраните раскладку. Настройка Button opacity меняет фон, надпись остаётся читаемой.

## Диагностика

- Красная линия показывает прогноз попадания в опасность при ручном управлении. Зелёная означает завершённый прогноз без обнаруженной угрозы в пределах горизонта. Жёлтая показывает неопределённость или неполное спасение. Голубая указывает направление крюка.
- **Idle**, **Predicting**, **Avoiding**, **Emergency** показывают состояние. **hit** показывает тики до опасности и горизонт. **hammer?** обозначает смоделированный удар. **delta-v** обозначает расхождение скорости, которое может возникнуть и по другой причине. **budget** означает, что поиск прерван.
- Счётчик runs включает отдельные сценарии внешнего воздействия. Выводятся время вычисления, среднее, p95 и p99 последних 128 замеров, оценка FPS клиента и пиковый RSS процесса в МиБ. RSS включает весь процесс. Это не объём одного модуля.

## Исходники и воспроизводимость

Официальный [DDNet 8eb72cb4c2c07a5006fa885344c2f7faf5a7e7c9](https://github.com/ddnet/ddnet/tree/8eb72cb4c2c07a5006fa885344c2f7faf5a7e7c9) загружается в Actions вместе с привязанными подмодулями. prepare.sh проверяет SHA, запускает тесты планировщика и применяет apply.py, physics.py и settings.py. Подмена базовой ревизии или неточное совпадение проверяемых фрагментов прерывает подготовку. Изменения хранятся в этой ветке, основная ветка не требуется. Лицензия DDNet распространяется на его исходный код.

- module/avoid_search.h задаёт последовательности действий, удаляет дубликаты ввода, уточняет четыре лучших варианта, выбирает завершённый результат и сдвигает план между тиками.
- module/avoid.h запускает штатную цепочку OnDirectInput, OnPredictedInput, Tick, Move и Quantize. Отдельная копия мира сохраняет порядок персонажей и состояние переключателей. Повторно используются персонажи при совпадении списков. Для смешанных миров применяется копирование штатных типов предсказания. Двери учитываются через общую сетку ограничений, доступную пробным расчётам для чтения.
- tests/test_search.cpp проверяет логику выбора на искусственных исходах. tests/world.cpp запускается только в отдельной Linux-сборке Actions. Он сравнивает ручной ввод, планировщик [318537d](https://github.com/nazar0205/ddnetclient/commit/318537df62d0ad8906049ffb2ed24a86cace3915) и текущую версию в одинаковых клиентских мирах. Результаты лежат в артефакте **avoid-physics** и в журнале задания **physics**.
- Для повторного запуска отправьте изменение кода в avoid/ в ветке avoid-android. Если GitHub показывает кнопку Run workflow, можно выбрать эту ветку вручную. Сборка APK выполняется скриптом DDNet для arm64 в режиме Release. SHA фиксирует исходники, подпись, код версии и окружение CI могут отличаться.

## Подпись обновлений

Для обновления требуется тот же сертификат. Если владелец уже располагает защищённым ключом, в настройках репозитория в Secrets and variables → Actions задайте три секрета **AVOID_KEYSTORE_BASE64**, **AVOID_KEY_ALIAS** и **AVOID_KEY_PASSWORD**. Первый содержит хранилище в Base64, второй — alias, третий — общий пароль хранилища и ключа. Храните резервную копию отдельно. Не публикуйте ключ и пароль в коде или журналах. При частичной настройке сборка останавливается. Без всех трёх секретов создаётся разовый тестовый ключ и выдаётся предупреждение. Прежний временный ключ восстановить из APK нельзя.

## Ограничения

Будущий ввод игроков неизвестен. Перебирается ограниченный набор сценариев удержания, отпускания, разворота, встречного движения и ударов двух ближайших игроков с молотками. Для удара вызывается штатная логика DDNet. Гарантий спасения нет. Ping Compensation учитывает разницу тиков клиента, без повторного проигрывания уже предсказанного пинга. Сценарий lead10 задаёт опережение, drop3 пропускает каждое третье обновление ввода. Полного сетевого обмена в этих тестах нет.

Для телепортов используются современные правила сброса крюка, для нескольких выходов берётся первый и прогноз считается неопределённым. Особые серверные настройки, случайные выходы, невидимые сущности и коррекции сервера могут изменить исход. Проверка переключателей зависит от полученного состояния карты. Отдельные классы игровых сущностей и будущие события доступны только в пределах штатного клиентского предсказания. Тесты коротких траекторий не подтверждают стабильность реального телефона или работу на любой карте.

[История изменений ветки](https://github.com/nazar0205/ddnetclient/commits/avoid-android/)

## Auto Hammer 360 (экспериментально)

Вкладка **Hammer**: Auto Hammer 360 (по умолчанию выключен) и Ignore Frozen (по умолчанию включён). Работает независимо от Avoid, только с выбранным молотом, в тренировочной среде с разрешённой автоматизацией. Проверяется штатная геометрия удара и перезарядка; выбирается ближайшая подходящая цель независимо от направления прицела. Ignore Frozen исключает обычный, глубокий и живой фриз из выбора цели, но другой персонаж может случайно попасть в область одного удара. Ручной огонь, смена оружия, новый крюк и активная коррекция Avoid имеют приоритет. Не увеличивает серверную дальность или скорость молота. Сетевые задержки могут приводить к промахам. Проверка на Android пока не проведена.

### Strict Ignore Frozen update

The existing Ignore Frozen toggle now rejects a whole swing if its predicted hit circle overlaps any known frozen, deep-frozen or live-frozen collidable tee (with a 0.25-unit rounding guard). A blocked target is skipped; another eligible target may be chosen. This is a conservative filter, not a server-side guarantee under latency. The input pulse now advances the original controls counter instead of maintaining a separate offset, preserving the counter through disable/reset; per-tick guards reset on map reset, death and dummy disconnect. Squared distances and an early reach check reduce work; no intentional delay is added. Normal cooldown, hook/manual control priority, and server limits still apply.

## Hook Aim Assist (experimental)

Independent Aim tab: Hook Aim (off by default), FOV 1–360 degrees (60 default, total cone width), Predict Target and Draw Aim FOV. Only adjusts aim on a manual hook press; does not auto-press or release hook. Frozen players are eligible. Uses current tuning, target velocity/direction, gravity, ground/air acceleration, friction and map collision for short bounded predictions, and verifies discrete hook segments with map collision and other eligible tees. Prioritizes angular proximity to manual aim and preserves an already valid manual ray; no target means original input. Avoid and manual weapon input take priority. Prediction assumes known movement direction continues, not future unseen jumps, reversals, teleports or server latency; max 16 simulated ticks and 24 candidate rays. Intended for training on servers allowing automation. Android performance and actual hook hit rate require device/network testing.

## AI Dummy (experimental)

Dummy tab: Off / Aggressive / Guardian, follow distance (300 default), target range (800), search horizon (14 ticks), CPU budget (3000 us). Only controls the background dummy connection while the main tee is controlled. Off on connection/map reset, dummy switch or disconnect. Intended exclusively for private training or servers permitting automation. Aggressive excludes the owner, selects visible unfrozen candidates, and scores projected proximity to freeze and actual frozen state using isolated DDNet rollouts with movement, hook and hammer. Guardian prioritizes a frozen owner, then exact names explicitly entered as a comma-separated whitelist (session-only, names are not authenticated identities); otherwise follows at a distance. Guardian rejects trial hooks attached to unrelated tees and avoids deliberate collateral hammer hits. The planner checks own freeze/death risk, has bounded short-horizon search and stops if no safe completed trial. No global route finding, no guarantee of rescuing deep freeze or winning fights; future opponent actions, latency and map mechanics are uncertain. The first implementation needs live private-server and Android performance testing.

## Manual Hook Priority

Opt-in checkbox in Avoid > Hook (default off to preserve existing behavior). Only while the user's hook input is held and the predicted core is HOOK_GRABBED with a valid other player attached, Avoid keeps the hook and manual aim unchanged throughout every candidate, including emergency, delayed release, rehook, and beam refinements. Steering, braking and jumps remain available. Ground/wall/ceiling anchors, flying or idle hooks, and releasing the button use the usual Avoid settings immediately. The setting keeps the previous config key. This only constrains Avoid, not server hook duration, collisions, teleports, freeze or other server mechanics. The separate Hook Aim feature may still correct a new manual hook press when Avoid has not overridden input. With priority on, an otherwise preventable freeze may be unavoidable without releasing the hook.

## Aggressive AI 2.0 (experimental)

Aggressive-only power presets (Normal / Strong / Extreme), aggression 0–100, separate 6–50 tick prediction slider, Combat Prediction, Freeze Intelligence, Combo Engine, Counter Intelligence, Local Navigation, Session Learning and Adaptive Performance. Guardian keeps the original planner and 6–24 tick horizon. Combat uses short candidate screening, a bounded shortlist of equal-depth observed/evade/counter rollouts and worst-case-weighted scoring; it falls back to a completed short trial when the CPU budget cannot finish long verification, or neutral when no safe result was found. Multi-stage plans have timed direction/jump/hook/hammer changes; the original DDNet prediction world is copied before simulation. A fixed 13x13 local geometric search proposes a safe waypoint, then rollouts check physics; it is not global navigation. Session adaptation is a bounded observed-progress heuristic, not a trained model; it resets on disconnect/switch. The CPU budget remains 0.5–6 ms, adaptive mode halves it during slow frames and shortens depth. Extreme allows 50 ticks but does not guarantee completion. All automation is for private training or permitted servers. No measured improvement in win rate, route completion or Android FPS yet; real matches and device tests are required.
Target ranking uses current/short extrapolated distance, freeze proximity, occlusion penalty and a small lock bonus to avoid aimless switching. Observed own freeze applies a one-time negative session adjustment.

## Air Hold (experimental)

Android default touch layout adds HOLD below Avoid; the non-repeating toggle is green when enabled. Console command `toggle cl_avoid_air_hold 0 1` can also be bound to a custom button. Existing saved touch layouts may need a manual button or a reset to the default layout. HOLD remembers the predicted activation position and evaluates short physics rollouts of terrain hook pulses and lateral braking, with a 2.5 ms search budget. The Hold settings tab offers auto rehook and position tolerance. Avoid safety overrides take precedence. Manual movement, jumping, hooking or firing cancels HOLD, as do player death, switching dummy and resetting. No player attachments are intentionally selected. Without a suitable anchor or when server physics prevent equilibrium, the HUD reports no anchor/no safe plan or out of reach. This is not noclip or a gravity override; exact stationary hovering is not guaranteed. Private training/permitted automation only. Live Android stability not measured yet.

## Dummy AI 3.0 (experimental)

Guardian and Aggressive now use the same two-stage planner with separate horizons up to 50 ticks (power and frame budget limit actual depth). Hybrid attacks non-allies, prioritizes rescue and follows the owner when no opponent is selected. Aggressive Auto Rescue, Advanced Self Defense and Predictive Rescue are in Team settings, on by default. The shared comma-separated exact-name whitelist remains session-only; owner is always allied. Nonallies alone are combat targets; hammer collision checks and new hook ray screening protect allies, and simulated/current attachments are checked. Incidental contact due to network motion is still possible. Guardian never deliberately attacks other players. Rescue selection predicts short free motion toward hazard tiles and gives owner priority inside configured range. After five observed safe ticks the rescue task ends, with a follow/verification phase before it does. Self-freeze/death rejects a rollout immediately; near-hazard cost, threat reaction simulations and urgent braking/jump/terrain hook candidates improve defense. If no completed safe short plan exists the planner can fall back to a non-swing trial that survived longest, not a guarantee of rescue. Navigation is local and prediction does not cover every server mechanic. No measured improvement in live matches yet.

### Air Hold 2.0 — glide and auto climb

Left/right movement now steers HOLD without cancelling it. While moving, the horizontal goal follows the character and the saved height is scored separately from horizontal speed. Releasing movement captures the current X, keeping the previous height. Auto Climb (default on) checks the forward corridor and raises the desired height to the first geometrically clear level up to 192 units above the current position. It keeps that higher line after the obstacle; physics rollouts still have to complete safely. The planner tests forward anchors, hook pulses, rehooks, lateral braking and jump-assisted climbing within a 4 ms search budget; Glide speed (2–10 units/tick target, default 6) is a target rather than guaranteed movement speed. No changes to server physics. An unhookable wall, absent ceiling/anchor, blocked overhead space or server restrictions may prevent a climb or height hold. Manual jump/hook/fire still cancel, Avoid safety still has priority. The Android HOLD bind is unchanged. Live glide/climb success and FPS are not yet measured.

### Moving-opponent diagnostic replay

Test-only diagnostic, no production AI changes. Original moving benchmark unchanged. Logs `DIAG case` classify each of 120 problematic fixtures at tick 60, with actual hammer hit flag, hook attachment, minimum gap, position range, freeze timing and owner proximity; `DIAG tick` records all inputs and trajectories for baseline failures through up to 180 ticks. Two separate 60-tick comparison variants move the owner out of the original path or disable adaptive scheduling (this changes depth as well as time budget). The classifications describe observed failure stages, not proven causal mechanisms. `DIAG summary` gives grouped results and verifies classification completeness. Results appear in the physics artifact. Test-only offline training environment.

## AVOID — Obsidian UI

Native graphical settings with 12 scrollable sections, graphite background and accent themes. The generator creates 94 setting rows and their Guide entries from the existing integer configuration registry; the shared whitelist remains a separate session-only text field. Guide has English/Russian explanations, defaults, ranges and a jump-to-setting button. Search spans names, commands and descriptions. The old configuration variables/defaults and simulation modules are unchanged. Overview shows measured status strings, FPS estimate, configured depth and shared CPU ledger. System includes favorites, compact layout, accent/opacity, two saved settings profiles and validated clipboard import/export; profiles exclude active Avoid/Dummy/HOLD state and ally names, and never execute imported text as commands. Saved profiles use compact names to fit DDNet's native 2048-byte config line limit. The Binds tab lists exact toggles, including `avoid_dummy_cycle` (0→1→2→3→0); native `toggle` accepts exactly two values. Use Manage to assign/clear the first matching keyboard binding, confirm conflicts, copy commands, or create/update/delete the first matching touch button. New button position, size, label, color and opacity persist in the existing touch JSON; legacy buttons remain unchanged until edited. Overlaps and pending native touch-editor changes are rejected. Only exact known standalone toggles have repeat suppression. Old manual layouts remain usable. UI appearance and touch behavior require real Android validation; CI compiles and exercises physics, not visual interactions.

## Legion AI — phase 1 (native two connections)

Main mode is session-only: `cl_avoid_main_mode 0` manual, `1` Aggressive, `2` Hybrid. Dummy retains 0/1/2/3 (Off/Aggressive/Guardian/Hybrid). Main and dummy planners are keyed by physical connection, not camera selection. Active AI owns wire input; manual movement does not disable it. On pause/spectator/invalid state, output is neutral. Switching the selected character does not clear AI modes. The selected character's standalone Avoid/HOLD/Hammer/Aim input path is bypassed while AI owns it. `legion_stop` disables both modes and sends neutral releases at the next input callback, without disconnecting. Own connected characters are automatically allies, with the existing session whitelist and rescue logic. `toggle cl_avoid_follow_main 0 1` optionally returns the dummy to the main character when idle or outside its follow distance plus 128 units. The two controllers share the existing tick ledger and divide the nominal CPU budget when both are active. Squad in Obsidian UI manages the two real native connections; no additional network slots are advertised. Older profiles remain importable because the new controls are excluded from the existing profile schema. Native integration, switching, Android performance and recovery require live authorized-server verification; no extra dummy connections or Freeze Intelligence 2.0 planner changes in phase 1.
