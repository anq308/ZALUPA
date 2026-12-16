-- game/dota_addons/custom_suite/scripts/vscripts/modules/camera_control.lua
-- Module #1: Camera Control (Server Side)
-- Owns declarative camera settings schema, cross-field pitch validation, per-player
-- runtime telemetry in cs_runtime NetTable, and atomic preset reset RPC.

local Utils = require("core/utils")

local NETTABLE_RUNTIME = "cs_runtime"

local DEFAULT_DOTA_CAMERA = {
	distance = 1134,
	pitch_min = 35,
	pitch_max = 60,
	yaw = 0,
	height_offset = 0,
	hero_lock = false,
}

local CameraControl = {
	id = "camera_control",
	name = "Камера",
	category = "visual",
	order = 10,
	version = "1.0.0",
	description = "Управление дистанцией, плавным зумом, углами обзора (Pitch/Yaw), высотой и фиксацией камеры на герое.",
	dependencies = { "core" },
	conflicts = {},
	capabilities = { "exclusive:camera", "input:mouse_wheel", "hud:status_badge" },
	schema = {
		fields = {
			{
				key = "enabled",
				type = "bool",
				label = "Включить модуль камеры",
				description = "Активирует расширенное управление камерой через Panorama GameUI.",
				default = true,
			},
			{
				key = "distance",
				type = "number",
				label = "Дистанция камеры",
				description = "Удаление камеры от точки обзора (стандарт Dota 2: 1134).",
				min = 900,
				max = 3000,
				step = 25,
				unit = " px",
				default = 1450,
			},
			{
				key = "smooth_zoom",
				type = "bool",
				label = "Плавный зум",
				description = "Экспоненциальное сглаживание переходов при изменении дистанции.",
				default = true,
			},
			{
				key = "smooth_speed",
				type = "number",
				label = "Скорость сглаживания",
				description = "Коэффициент скорости интерполяции дистанции камеры.",
				min = 2,
				max = 25,
				step = 1,
				unit = "x",
				default = 12,
			},
			{
				key = "wheel_zoom_mode",
				type = "select",
				label = "Зум колесом мыши",
				description = "Модификатор для изменения дистанции колесом (при открытом меню не перехватывается).",
				default = "ctrl",
				options = {
					{ id = "off", label = "Выключен" },
					{ id = "ctrl", label = "Удерживая Ctrl" },
					{ id = "alt", label = "Удерживая Alt" },
					{ id = "shift", label = "Удерживая Shift" },
					{ id = "always", label = "Всегда (без модификатора)" },
				},
			},
			{
				key = "wheel_step",
				type = "number",
				label = "Шаг зума",
				description = "Изменение дистанции за один щелчок колеса или нажатие горячей клавиши.",
				min = 25,
				max = 250,
				step = 25,
				unit = " px",
				default = 75,
			},
			{
				key = "pitch_min",
				type = "number",
				label = "Минимальный наклон (Pitch Min)",
				description = "Минимальный вертикальный угол камеры (стандарт: 35°).",
				min = 20,
				max = 85,
				step = 1,
				unit = "°",
				default = 35,
			},
			{
				key = "pitch_max",
				type = "number",
				label = "Максимальный наклон (Pitch Max)",
				description = "Максимальный вертикальный угол камеры (стандарт: 60°).",
				min = 25,
				max = 89,
				step = 1,
				unit = "°",
				default = 60,
			},
			{
				key = "yaw",
				type = "number",
				label = "Поворот камеры (Yaw)",
				description = "Горизонтальный поворот камеры вокруг точки обзора (стандарт: 0°).",
				min = -180,
				max = 180,
				step = 5,
				unit = "°",
				default = 0,
			},
			{
				key = "height_offset",
				type = "number",
				label = "Смещение по высоте",
				description = "Сдвиг точки фокусировки камеры по вертикальной оси Z.",
				min = -200,
				max = 400,
				step = 10,
				unit = " u",
				default = 0,
			},
			{
				key = "terrain_adjustment",
				type = "bool",
				label = "Автоподстройка под рельеф",
				description = "Плавная коррекция высоты камеры в зависимости от высоты ландшафта.",
				default = true,
			},
			{
				key = "hero_lock",
				type = "bool",
				label = "Фиксация камеры на герое",
				description = "Привязать камеру к живому герою локального игрока (GameUI.SetCameraTarget).",
				default = false,
			},
			{
				key = "center_on_respawn",
				type = "bool",
				label = "Центрировать при возрождении",
				description = "Автоматически перемещать камеру на героя после респауна.",
				default = true,
			},
			{
				key = "key_zoom_in",
				type = "hotkey",
				label = "Клавиша: приблизить камеру",
				description = "Уменьшить дистанцию камеры на величину шага зума.",
				default = "KP_PLUS",
			},
			{
				key = "key_zoom_out",
				type = "hotkey",
				label = "Клавиша: отдалить камеру",
				description = "Увеличить дистанцию камеры на величину шага зума.",
				default = "KP_MINUS",
			},
			{
				key = "key_reset",
				type = "hotkey",
				label = "Клавиша: сброс к стандарту",
				description = "Мгновенно вернуть стандартную дистанцию (1134) и углы камеры Dota 2.",
				default = "BACKSPACE",
			},
			{
				key = "key_toggle_lock",
				type = "hotkey",
				label = "Клавиша: фиксация на герое",
				description = "Быстро включить или выключить привязку камеры к герою.",
				default = "F7",
			},
		},
	},
}

function CameraControl:OnInit(ctx)
	self._ctx = ctx
	self._guardPitchFix = {}

	ctx.eventBus:Subscribe("settings:changed", self.id, function(ev)
		if ev and ev.moduleId == self.id then
			self:_OnSettingsChanged(ev.playerID, ev.key, ev.settings)
		end
	end)

	ctx.eventBus:Subscribe("settings:module_reset", self.id, function(ev)
		if ev and ev.moduleId == self.id then
			self:_PublishRuntime(ev.playerID)
		end
	end)

	ctx.eventBus:Subscribe("settings:all_reset", self.id, function(ev)
		if ev then
			self:_PublishRuntime(ev.playerID)
		end
	end)

	ctx.eventBus:Subscribe("settings:imported", self.id, function(ev)
		if ev then
			self:_EnforcePitchInvariant(ev.playerID)
			self:_PublishRuntime(ev.playerID)
		end
	end)
end

function CameraControl:OnPlayerConnected(playerID)
	self:_EnforcePitchInvariant(playerID)
	self:_PublishRuntime(playerID)
end

function CameraControl:OnHeroSpawned(playerID, _hero)
	self:_PublishRuntime(playerID)
end

function CameraControl:_EnforcePitchInvariant(playerID)
	if self._guardPitchFix[playerID] then
		return
	end
	local s = self._ctx.settings:GetModuleSettings(playerID, self.id)
	if not s then
		return
	end
	local pMin = tonumber(s.pitch_min) or 35
	local pMax = tonumber(s.pitch_max) or 60
	if pMin > pMax then
		self._guardPitchFix[playerID] = true
		self._ctx.settings:SetValue(playerID, self.id, "pitch_max", pMin, false)
		self._guardPitchFix[playerID] = nil
	end
end

function CameraControl:_OnSettingsChanged(playerID, changedKey, _settings)
	if changedKey == "pitch_min" or changedKey == "pitch_max" then
		self:_EnforcePitchInvariant(playerID)
	end
	self:_PublishRuntime(playerID)
end

function CameraControl:_PublishRuntime(playerID)
	local s = self._ctx.settings:GetModuleSettings(playerID, self.id)
	if not s then
		return
	end
	CustomNetTables:SetTableValue(NETTABLE_RUNTIME, "camera_" .. Utils.GetPlayerKey(playerID), Utils.EncodeForNetTable({
		enabled = s.enabled,
		distance = s.distance,
		heroLock = s.hero_lock,
		updatedAt = GameRules:GetGameTime(),
	}))
end

function CameraControl:OnClientAction(playerID, action, _payload)
	if action == "apply_dota_defaults" then
		self._ctx.settings:SetValue(playerID, self.id, "distance", DEFAULT_DOTA_CAMERA.distance, false)
		self._ctx.settings:SetValue(playerID, self.id, "pitch_min", DEFAULT_DOTA_CAMERA.pitch_min, false)
		self._ctx.settings:SetValue(playerID, self.id, "pitch_max", DEFAULT_DOTA_CAMERA.pitch_max, false)
		self._ctx.settings:SetValue(playerID, self.id, "yaw", DEFAULT_DOTA_CAMERA.yaw, false)
		self._ctx.settings:SetValue(playerID, self.id, "height_offset", DEFAULT_DOTA_CAMERA.height_offset, false)
		self._ctx.settings:SetValue(playerID, self.id, "hero_lock", DEFAULT_DOTA_CAMERA.hero_lock, false)
		local player = PlayerResource:GetPlayer(playerID)
		if player then
			CustomGameEventManager:Send_ServerToPlayer(player, "cs_toast", {
				kind = "info",
				message = "Камера возвращена к стандарту Dota 2 (1134 px)",
			})
		end
		return true
	end
	return false
end

function CameraControl:OnShutdown()
	self._guardPitchFix = {}
	self._ctx = nil
end

return CameraControl
