-- game/dota_addons/custom_suite/scripts/vscripts/core/bootstrap.lua
-- Central server bootstrap wiring Dota 2 game events, CustomGameEventManager RPCs,
-- SettingsStore, TickScheduler, OrderPipeline and ModuleRegistry.

local Utils = require("core/utils")
local EventBus = require("core/event_bus")
local TickScheduler = require("core/tick_scheduler")
local OrderPipeline = require("core/order_pipeline")
local SettingsStore = require("core/settings_store")
local ModuleRegistry = require("core/module_registry")

local Bootstrap = {}
Bootstrap.__index = Bootstrap

function Bootstrap.New(options)
	options = type(options) == "table" and options or {}
	local self = setmetatable({}, Bootstrap)

	self.eventBus = EventBus.New()
	self.scheduler = TickScheduler.New()
	self.orderPipeline = OrderPipeline.New()
	self.settings = SettingsStore.New(self.eventBus, options.cloudEndpoint)
	self.registry = ModuleRegistry.New(self)

	self._gameEventListeners = {}
	self._customEventListeners = {}
	self._started = false

	return self
end

function Bootstrap:RegisterModule(moduleDef)
	return self.registry:Register(moduleDef)
end

function Bootstrap:Start()
	if self._started then
		return true
	end

	local gameMode = GameRules:GetGameModeEntity()
	if not gameMode then
		Warning("[CustomSuite][Bootstrap] GameMode entity unavailable during Start.\n")
		return false
	end

	self.orderPipeline:Install(gameMode)
	self.scheduler:Start(gameMode)

	local initOk = self.registry:InitAll()
	if not initOk then
		self:Shutdown()
		return false
	end

	self:_BindGameEvents()
	self:_BindCustomEvents()
	self:_RegisterConsoleCommands()

	-- Ensure any already-connected players (e.g., on script_reload in Workshop Tools) are synced.
	local playerCount = PlayerResource:GetPlayerCount()
	for playerID = 0, playerCount - 1 do
		if PlayerResource:IsValidPlayerID(playerID) then
			self.settings:EnsurePlayer(playerID)
			self.registry:NotifyPlayerConnected(playerID)
		end
	end

	self._started = true
	print("[CustomSuite] Bootstrap started successfully.")
	return true
end

function Bootstrap:Shutdown()
	self.registry:ShutdownAll()
	self.scheduler:Stop()
	self.orderPipeline:Uninstall()

	for _, listenerId in ipairs(self._gameEventListeners) do
		StopListeningToGameEvent(listenerId)
	end
	self._gameEventListeners = {}

	for _, listenerId in ipairs(self._customEventListeners) do
		CustomGameEventManager:UnregisterListener(listenerId)
	end
	self._customEventListeners = {}

	self.eventBus:Clear()
	self._started = false
end

function Bootstrap:_SendToast(playerID, kind, message, extra)
	local player = PlayerResource:GetPlayer(playerID)
	if not player then
		return
	end
	local payload = {
		kind = tostring(kind or "info"),
		message = tostring(message or ""),
	}
	if type(extra) == "table" then
		for k, v in pairs(extra) do
			payload[k] = v
		end
	end
	CustomGameEventManager:Send_ServerToPlayer(player, "cs_toast", payload)
end

function Bootstrap:_BindGameEvents()
	local idConnect = ListenToGameEvent("player_connect_full", function(event)
		local playerID = event and event.PlayerID
		if playerID ~= nil and PlayerResource:IsValidPlayerID(playerID) then
			self.settings:EnsurePlayer(playerID)
			self.registry:NotifyPlayerConnected(playerID)
		end
	end, nil)
	table.insert(self._gameEventListeners, idConnect)

	local idSpawn = ListenToGameEvent("npc_spawned", function(event)
		local entIndex = event and event.entindex
		if not entIndex then
			return
		end
		local unit = EntIndexToHScript(entIndex)
		if not unit or not IsValidEntity(unit) then
			return
		end
		if unit.IsRealHero and unit:IsRealHero() and not unit:IsIllusion() then
			local playerID = unit:GetPlayerOwnerID()
			if PlayerResource:IsValidPlayerID(playerID) then
				self.settings:EnsurePlayer(playerID)
				self.registry:NotifyHeroSpawned(playerID, unit)
				local player = PlayerResource:GetPlayer(playerID)
				if player then
					CustomGameEventManager:Send_ServerToPlayer(player, "cs_hero_spawned", {
						heroIndex = unit:entindex(),
						isRespawn = tonumber(event.is_respawn) or 0,
					})
				end
			end
		end
	end, nil)
	table.insert(self._gameEventListeners, idSpawn)

	local idState = ListenToGameEvent("game_rules_state_change", function()
		local state = GameRules:State_Get()
		self.eventBus:Emit("game:state_changed", { state = state })
		if state == DOTA_GAMERULES_STATE_GAME_IN_PROGRESS then
			local count = PlayerResource:GetPlayerCount()
			for playerID = 0, count - 1 do
				if PlayerResource:IsValidPlayerID(playerID) then
					self.settings:SyncPlayer(playerID)
				end
			end
		end
	end, nil)
	table.insert(self._gameEventListeners, idState)
end

function Bootstrap:_BindCustomEvents()
	local function listen(eventName, handler)
		local id = CustomGameEventManager:RegisterListener(eventName, function(_, event)
			if type(event) ~= "table" then
				return
			end
			local playerID = event.PlayerID
			if playerID == nil or not PlayerResource:IsValidPlayerID(playerID) then
				return
			end
			Utils.SafeCall("CustomEvent:" .. eventName, handler, playerID, event)
		end)
		table.insert(self._customEventListeners, id)
	end

	listen("cs_request_sync", function(playerID)
		self.registry:PublishManifest()
		self.settings:EnsurePlayer(playerID)
		self.settings:SyncPlayer(playerID)
	end)

	listen("cs_set_setting", function(playerID, event)
		local moduleId = tostring(event.moduleId or "")
		local key = tostring(event.key or "")
		local forceRebind = Utils.ToBool(event.forceRebind, false)
		local ok, status, extra = self.settings:SetValue(playerID, moduleId, key, event.value, forceRebind)
		if not ok then
			if status == "hotkey_conflict" and type(extra) == "table" then
				self:_SendToast(playerID, "warn",
					string.format("Клавиша уже занята: %s.%s", tostring(extra.moduleId), tostring(extra.label)),
					{
						conflictModule = extra.moduleId,
						conflictKey = extra.key,
					}
				)
				-- Re-sync so client reverts optimistic control state.
				self.settings:SyncPlayer(playerID)
			else
				self:_SendToast(playerID, "error", "Ошибка сохранения настройки: " .. tostring(status))
			end
		elseif extra then
			self:_SendToast(playerID, "info",
				string.format("Клавиша переназначена (снята с %s)", tostring(extra.label))
			)
		end
	end)

	listen("cs_reset_module", function(playerID, event)
		local moduleId = tostring(event.moduleId or "")
		if self.settings:ResetModule(playerID, moduleId) then
			self:_SendToast(playerID, "info", "Настройки модуля сброшены: " .. moduleId)
		end
	end)

	listen("cs_reset_all", function(playerID)
		if self.settings:ResetAll(playerID) then
			self:_SendToast(playerID, "info", "Все настройки сброшены к значениям по умолчанию")
		end
	end)

	listen("cs_export_config", function(playerID)
		local player = PlayerResource:GetPlayer(playerID)
		if not player then
			return
		end
		local jsonStr = self.settings:ExportJSON(playerID)
		if jsonStr then
			CustomGameEventManager:Send_ServerToPlayer(player, "cs_config_exported", {
				payload = jsonStr,
			})
			self:_SendToast(playerID, "success", "Конфиг сформирован в формате JSON")
		else
			self:_SendToast(playerID, "error", "Не удалось сериализовать конфиг")
		end
	end)

	listen("cs_import_config", function(playerID, event)
		local ok, status = self.settings:ImportJSON(playerID, event.payload, false)
		if ok then
			self:_SendToast(playerID, "success", "Конфигурация успешно импортирована")
		else
			self:_SendToast(playerID, "error", "Ошибка импорта JSON: " .. tostring(status))
		end
	end)

	listen("cs_cloud_save", function(playerID)
		self.settings:SaveToCloud(playerID, function(ok, status)
			if ok then
				self:_SendToast(playerID, "success", "Конфиг сохранён в облаке")
			elseif status == "cloud_not_configured" then
				self:_SendToast(playerID, "info", "Облачный URL не задан; используется локальное сохранение")
			else
				self:_SendToast(playerID, "error", "Ошибка облачного сохранения: " .. tostring(status))
			end
		end)
	end)

	listen("cs_module_action", function(playerID, event)
		local moduleId = tostring(event.moduleId or "")
		local action = tostring(event.action or "")
		self.registry:DispatchClientAction(playerID, moduleId, action, event.payload)
	end)
end

function Bootstrap:_RegisterConsoleCommands()
	if not (Convars and Convars.RegisterCommand) then
		return
	end
	Convars:RegisterCommand("cs_status", function()
		local report = self.registry:GetCompatibilityReport()
		print(string.format("[CustomSuite] compatOk=%s errors=%d warnings=%d",
			tostring(report.ok), #report.errors, #report.warnings))
		for id, mod in pairs(self.registry:GetAll()) do
			print(string.format("  - %s v%s [%s]", id, mod.version, mod.category))
		end
	end, "Print CustomSuite loaded modules and compatibility report", FCVAR_NONE)

	Convars:RegisterCommand("cs_reset_settings", function()
		local count = PlayerResource:GetPlayerCount()
		for playerID = 0, count - 1 do
			if PlayerResource:IsValidPlayerID(playerID) then
				self.settings:ResetAll(playerID)
			end
		end
		print("[CustomSuite] Reset settings for all players.")
	end, "Reset CustomSuite settings for all players", FCVAR_NONE)
end

return Bootstrap
