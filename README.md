# DOTKAXE — CustomSuite (Dota 2 Workshop Tools)

Модульный фреймворк для кастомной игры Dota 2 Workshop Tools (Server Lua VScript + Client Panorama UI) с единым schema-driven меню, менеджером горячих клавиш, тройным сохранением настроек и проверкой межмодульной совместимости.

## Декомпозиция функциональности (референс `uc.zone/dota2`)

| Модуль | Статус | Назначение в рамках кастомной игры |
|---|---|---|
| `core` | Готов | Единое меню, хоткеи, проверка совместимости, мультиплексоры `SetThink`/`SetExecuteOrderFilter`/`SetMouseCallback`, хранение настроек |
| `camera_control` | Готов | Дистанция 900–3000 px, плавный зум, колесо мыши с модификатором, Pitch/Yaw/Height/Terrain, Hero Lock, центрирование при респауне, 4 хоткея |
| `visible_by_enemy` | Планируется | Индикация видимости врагом (`CanEntityBeSeenByMyTeam`), ближайшие варды и невидимые враги |
| `heroes_info` | Планируется | Панель/оверлеи HP, MP, кулдаунов способностей, предметов и баффов |
| `map_info` | Планируется | Таймер/HP Рошана, варды, смоки, телепорты, активность лагерей |
| `auto_lasthit` | Планируется | Авто-ластхит, денай и харрас по хоткею через `ExecuteOrderFromTable` |
| `kill_stealer` | Планируется | Расчёт точного урона с учётом физ./маг. резиста и добивание способностями/предметами |
| `combo_runner` | Планируется | Настраиваемая последовательность предметов и способностей по цели у курсора |
| `auto_dodger` | Планируется | Перехват вражеских кастов через `OrderPipeline` и защитные реакции |
| `custom_cosmetics` | Планируется | Серверная подмена моделей/пропов/эффектов в лобби кастомной игры |

## Структура файлов (`D:\DOTKAXE`)

### Сервер (`game/dota_addons/custom_suite/`)
- `addoninfo.txt` — KV3 манифест аддона (`dota`, до 10 игроков)
- `scripts/custom_net_tables.txt` — регистрация NetTables (`cs_modules`, `cs_settings`, `cs_runtime`)
- `scripts/vscripts/addon_game_mode.lua` — точка входа (`Precache`, `Activate`)
- `scripts/vscripts/core/utils.lua` — валидация, санитизация схем, `xpcall`, URL-safe Base64, белый список клавиш
- `scripts/vscripts/core/event_bus.lua` — шина событий между Lua-модулями
- `scripts/vscripts/core/tick_scheduler.lua` — единый `SetThink` планировщик с изоляцией ошибок
- `scripts/vscripts/core/order_pipeline.lua` — единый `SetExecuteOrderFilter` мультиплексор с приоритетами
- `scripts/vscripts/core/settings_persistence.lua` — сохранение: `FCVAR_ARCHIVE` Base64, JSON Export/Import, HTTP Cloud (`CreateHTTPRequestScriptVM`)
- `scripts/vscripts/core/settings_store.lua` — реестр схем, состояние по `PlayerID`, защита от конфликта хоткеев, синхронизация NetTables
- `scripts/vscripts/core/module_registry.lua` — реестр модулей, топологическая сортировка, проверка зависимостей/конфликтов/эксклюзивных возможностей
- `scripts/vscripts/core/bootstrap.lua` — связка игровых событий, RPC `CustomGameEventManager` и консольных команд (`cs_status`, `cs_reset_settings`)
- `scripts/vscripts/modules/camera_control.lua` — серверная часть модуля камеры

### Клиент Panorama (`content/dota_addons/custom_suite/panorama/`)
- `layout/custom_game/custom_ui_manifest.xml` — подключение HUD
- `layout/custom_game/custom_suite_hud.xml` — разметка единого меню, сниппеты контролов, HUD-индикатор и тосты
- `styles/custom_game/cs_layout.css` — каркас окна, лаунчер, сайдбар, статус-бар, тосты
- `styles/custom_game/cs_controls.css` — контролы настроек, слайдеры, дропдауны, хоткеи, панель профилей
- `scripts/custom_game/core/client_infra.js` — `Net`-утилиты, `EventBus`, мультиплексор `SetMouseCallback`, `StatusHud`
- `scripts/custom_game/core/client_core.js` — `Store`, клиентский реестр `Modules`, RPC-мост, подписки NetTables/GameEvents
- `scripts/custom_game/core/hotkey_manager.js` — динамические бинды `Game.CreateCustomKeyBind` + `Game.AddCommand` (`+`/`-`) без фантомных срабатываний
- `scripts/custom_game/core/menu_controls.js` — фабрика UI-контролов из схемы с in-place синхронизацией
- `scripts/custom_game/core/menu_controller.js` — логика окна меню, вкладок, профилей JSON и уведомлений
- `scripts/custom_game/modules/camera_control.js` — клиентская часть модуля камеры (`GameUI.SetCamera*`)

### Утилиты и тесты
- `install_to_dota.ps1` — копирование или символическая линковка аддона в каталог `dota 2 beta`
- `tests/verify_suite.py` — аудит KV3, XML, сниппетов, Panorama CSS (по `ModDota/dota-data/css.json`), Lua и кросс-слойных контрактов
- `tests/test_panorama_runtime.mjs` — поведенческий прогон клиентских JS-модулей в эмуляторе Panorama API

## Установка и запуск

```powershell
# 1. Скопировать аддон в Dota 2 (автопоиск D:\steam\steamapps\common\dota 2 beta)
powershell -ExecutionPolicy Bypass -File D:\DOTKAXE\install_to_dota.ps1

# Или с симлинками (нужен запуск от администратора, удобно для live-редактирования):
powershell -ExecutionPolicy Bypass -File D:\DOTKAXE\install_to_dota.ps1 -Mode Link
```

Затем открыть **Dota 2 Workshop Tools**, выбрать аддон `custom_suite` и запустить карту командой в VConsole:

```text
dota_launch_custom_game custom_suite dota
```

## Локальная проверка кода

```powershell
node D:\DOTKAXE\tests\test_panorama_runtime.mjs
python D:\DOTKAXE\tests\verify_suite.py
```
