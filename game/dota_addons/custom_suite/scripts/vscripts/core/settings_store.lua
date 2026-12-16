-- game/dota_addons/custom_suite/scripts/vscripts/core/settings_store.lua
-- Per-player schema registry, validated settings state, hotkey collision guard,
-- and CustomNetTables synchronization. Persistence delegated to SettingsPersistence.

local Utils = require("core/utils")
local SettingsPersistence = require("core/settings_persistence")

local SettingsStore = {}
SettingsStore.__index = SettingsStore

local NETTABLE_NAME = "cs_settings"

SettingsStore.CORE_SCHEMA = {
	id = "core",
	name = "Основные и меню",
	category = "system",
	order = 0,
	version = "1.0.0",
	description = "Глобальные настройки интерфейса, горячая клавиша меню и профили конфигурации.",
	fields = {
		{
			key = "menu_toggle_key",
			type = "hotkey",
			label = "Открыть / закрыть меню",
			description = "Горячая клавиша переключения единого окна настроек.",
			default = "F6",
		},
		{
			key = "show_toggle_button",
			type = "bool",
			label = "Кнопка меню на HUD",
			description = "Показывать компактную кнопку открытия меню в левом верхнем углу.",
			default = true,
		},
		{
			key = "show_status_hud",
			type = "bool",
			label = "Индикатор активных модулей",
			description = "Отображать компактную панель состояния активных модулей на HUD.",
			default = true,
		},
		{
			key = "play_ui_sounds",
			type = "bool",
			label = "Звуки интерфейса",
			description = "Воспроизводить системные звуки Dota 2 при переключении опций.",
			default = true,
		},
	},
}

function SettingsStore.New(eventBus, cloudEndpoint)
	local self = setmetatable({}, SettingsStore)
	self._eventBus = eventBus
	self._persistence = SettingsPersistence.New(cloudEndpoint)
	self._schemas = {}
	self._fieldMaps = {}
	self._players = {}

	self:RegisterSchema(SettingsStore.CORE_SCHEMA)
	return self
end

function SettingsStore:RegisterSchema(schema)
	if type(schema) ~= "table" or type(schema.id) ~= "string" or schema.id == "" then
		return false
	end
	self._schemas[schema.id] = schema
	local fieldMap = {}
	if type(schema.fields) == "table" then
		for _, field in ipairs(schema.fields) do
			if type(field) == "table" and type(field.key) == "string" and field.key ~= "" then
				fieldMap[field.key] = field
			end
		end
	end
	self._fieldMaps[schema.id] = fieldMap

	for playerID, pState in pairs(self._players) do
		self:_EnsureModuleDefaults(pState, schema.id)
		self:SyncPlayer(playerID)
	end
	return true
end

function SettingsStore:GetSchema(moduleId)
	return self._schemas[moduleId]
end

function SettingsStore:GetAllSchemas()
	return self._schemas
end

function SettingsStore:_EnsureModuleDefaults(playerState, moduleId)
	local schema = self._schemas[moduleId]
	if not schema then
		return
	end
	playerState.modules[moduleId] = playerState.modules[moduleId] or {}
	local modSettings = playerState.modules[moduleId]
	if type(schema.fields) == "table" then
		for _, field in ipairs(schema.fields) do
			if modSettings[field.key] == nil then
				modSettings[field.key] = Utils.SanitizeFieldValue(field, field.default)
			end
		end
	end
end

function SettingsStore:_BuildDefaultState()
	local state = {
		version = 1,
		revision = 1,
		modules = {},
	}
	for moduleId, _ in pairs(self._schemas) do
		self:_EnsureModuleDefaults(state, moduleId)
	end
	return state
end

function SettingsStore:EnsurePlayer(playerID)
	if not PlayerResource or not PlayerResource:IsValidPlayerID(playerID) then
		return nil
	end
	if self._players[playerID] then
		return self._players[playerID]
	end

	local state = self:_BuildDefaultState()
	self._players[playerID] = state

	local localJson = self._persistence:ReadLocalConvarJSON(playerID)
	if localJson then
		self:ImportJSON(playerID, localJson, true)
	end

	self:SyncPlayer(playerID)

	if self._persistence:IsCloudConfigured() then
		self:LoadFromCloud(playerID)
	end

	return self._players[playerID]
end

function SettingsStore:GetPlayerState(playerID)
	return self._players[playerID] or self:EnsurePlayer(playerID)
end

function SettingsStore:GetModuleSettings(playerID, moduleId)
	local state = self:GetPlayerState(playerID)
	if not state then
		return nil
	end
	return state.modules[moduleId]
end

function SettingsStore:GetValue(playerID, moduleId, key)
	local modSettings = self:GetModuleSettings(playerID, moduleId)
	if not modSettings then
		return nil
	end
	return modSettings[key]
end

function SettingsStore:FindHotkeyConflict(playerID, targetModuleId, targetKey, hotkeyValue)
	if hotkeyValue == "NONE" then
		return nil
	end
	local state = self:GetPlayerState(playerID)
	if not state then
		return nil
	end
	for modId, fieldMap in pairs(self._fieldMaps) do
		local modValues = state.modules[modId]
		if modValues then
			for fKey, fDef in pairs(fieldMap) do
				if fDef.type == "hotkey" and not (modId == targetModuleId and fKey == targetKey) then
					if modValues[fKey] == hotkeyValue then
						return {
							moduleId = modId,
							key = fKey,
							label = fDef.label or fKey,
						}
					end
				end
			end
		end
	end
	return nil
end

function SettingsStore:SetValue(playerID, moduleId, key, rawValue, forceRebind)
	local state = self:GetPlayerState(playerID)
	if not state then
		return false, "invalid_player"
	end
	local fieldMap = self._fieldMaps[moduleId]
	if not fieldMap or not fieldMap[key] then
		return false, "unknown_setting"
	end

	local fieldDef = fieldMap[key]
	local sanitized, ok = Utils.SanitizeFieldValue(fieldDef, rawValue)
	if not ok then
		return false, "invalid_value"
	end

	local clearedConflict = nil
	if fieldDef.type == "hotkey" and sanitized ~= "NONE" then
		local conflict = self:FindHotkeyConflict(playerID, moduleId, key, sanitized)
		if conflict then
			if forceRebind then
				state.modules[conflict.moduleId][conflict.key] = "NONE"
				clearedConflict = conflict
			else
				return false, "hotkey_conflict", conflict
			end
		end
	end

	local modSettings = state.modules[moduleId]
	local oldValue = modSettings[key]
	if oldValue == sanitized and not clearedConflict then
		return true, "unchanged"
	end

	modSettings[key] = sanitized
	state.revision = (state.revision or 0) + 1

	self:SyncPlayer(playerID)
	self._persistence:SaveLocalConvar(playerID, state)

	if self._eventBus then
		self._eventBus:Emit("settings:changed", {
			playerID = playerID,
			moduleId = moduleId,
			key = key,
			oldValue = oldValue,
			newValue = sanitized,
			settings = Utils.DeepCopy(modSettings),
		})
		if clearedConflict then
			self._eventBus:Emit("settings:changed", {
				playerID = playerID,
				moduleId = clearedConflict.moduleId,
				key = clearedConflict.key,
				oldValue = sanitized,
				newValue = "NONE",
				settings = Utils.DeepCopy(state.modules[clearedConflict.moduleId]),
			})
		end
	end

	return true, "updated", clearedConflict
end

function SettingsStore:ResetModule(playerID, moduleId)
	local state = self:GetPlayerState(playerID)
	if not state or not self._schemas[moduleId] then
		return false
	end
	state.modules[moduleId] = {}
	self:_EnsureModuleDefaults(state, moduleId)
	state.revision = (state.revision or 0) + 1

	self:SyncPlayer(playerID)
	self._persistence:SaveLocalConvar(playerID, state)

	if self._eventBus then
		self._eventBus:Emit("settings:module_reset", {
			playerID = playerID,
			moduleId = moduleId,
			settings = Utils.DeepCopy(state.modules[moduleId]),
		})
	end
	return true
end

function SettingsStore:ResetAll(playerID)
	local state = self:GetPlayerState(playerID)
	if not state then
		return false
	end
	local prevRev = state.revision or 0
	local fresh = self:_BuildDefaultState()
	fresh.revision = prevRev + 1
	self._players[playerID] = fresh

	self:SyncPlayer(playerID)
	self._persistence:SaveLocalConvar(playerID, fresh)

	if self._eventBus then
		self._eventBus:Emit("settings:all_reset", {
			playerID = playerID,
		})
	end
	return true
end

function SettingsStore:ExportJSON(playerID)
	local state = self:GetPlayerState(playerID)
	if not state then
		return nil
	end
	return self._persistence:EncodeStateJSON(state)
end

function SettingsStore:ImportJSON(playerID, jsonString, silent)
	local state = self:GetPlayerState(playerID)
	if not state then
		return false, "invalid_player"
	end
	local baseState = self:_BuildDefaultState()
	local sanitizedState, status = self._persistence:DecodeAndSanitizeJSON(jsonString, self._fieldMaps, baseState)
	if not sanitizedState then
		return false, status
	end

	sanitizedState.revision = (state.revision or 0) + 1
	self._players[playerID] = sanitizedState

	self:SyncPlayer(playerID)
	self._persistence:SaveLocalConvar(playerID, sanitizedState)

	if not silent and self._eventBus then
		self._eventBus:Emit("settings:imported", {
			playerID = playerID,
		})
	end
	return true, "imported"
end

function SettingsStore:SyncPlayer(playerID)
	local state = self._players[playerID]
	if not state then
		return false
	end
	local encoded = Utils.EncodeForNetTable({
		version = state.version,
		revision = state.revision,
		cloudConfigured = self._persistence:IsCloudConfigured(),
		localConvarActive = self._persistence:CanUseLocalConvar(playerID),
		modules = state.modules,
	})
	CustomNetTables:SetTableValue(NETTABLE_NAME, Utils.GetPlayerKey(playerID), encoded)
	return true
end

function SettingsStore:SaveToCloud(playerID, callback)
	local state = self:GetPlayerState(playerID)
	if not state then
		if callback then
			callback(false, "invalid_player")
		end
		return false
	end
	return self._persistence:SaveToCloud(playerID, state, callback)
end

function SettingsStore:LoadFromCloud(playerID, callback)
	return self._persistence:LoadFromCloud(playerID, function(ok, bodyOrErr)
		if ok then
			local imported, status = self:ImportJSON(playerID, bodyOrErr, false)
			if callback then
				callback(imported, status)
			end
		elseif callback then
			callback(false, bodyOrErr)
		end
	end)
end

return SettingsStore
