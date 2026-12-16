-- game/dota_addons/custom_suite/scripts/vscripts/core/settings_persistence.lua
-- Persistence layer for SettingsStore:
--   1. Local FCVAR_ARCHIVE Convar (URL-safe Base64 JSON) for Workshop Tools / listen host
--   2. Offline JSON preset Export/Import with strict schema validation
--   3. Optional HTTP Cloud Save/Load via CreateHTTPRequestScriptVM + GetDedicatedServerKeyV3

local Utils = require("core/utils")

local SettingsPersistence = {}
SettingsPersistence.__index = SettingsPersistence

local CONVAR_LOCAL_CONFIG = "cs_saved_config_v1"
local MAX_IMPORT_BYTES = 16384
local CLOUD_VERSION_KEY = "custom_suite_v1"

function SettingsPersistence.New(cloudEndpoint)
	local self = setmetatable({}, SettingsPersistence)
	self._cloudEndpoint = (type(cloudEndpoint) == "string") and cloudEndpoint or ""
	self._localConvarRegistered = false
	self:_RegisterLocalConvar()
	return self
end

function SettingsPersistence:_RegisterLocalConvar()
	if self._localConvarRegistered then
		return
	end
	if Convars and Convars.RegisterConvar then
		Convars:RegisterConvar(
			CONVAR_LOCAL_CONFIG,
			"",
			"Archived Base64 JSON configuration for CustomSuite (local / Workshop Tools persistence)",
			FCVAR_ARCHIVE
		)
		self._localConvarRegistered = true
	end
end

function SettingsPersistence:IsCloudConfigured()
	return self._cloudEndpoint ~= ""
end

function SettingsPersistence:CanUseLocalConvar(playerID)
	if not self._localConvarRegistered then
		return false
	end
	if IsInToolsMode() then
		return playerID == 0
	end
	if not IsDedicatedServer() and playerID == 0 then
		return true
	end
	return false
end

function SettingsPersistence:EncodeStateJSON(state)
	if type(state) ~= "table" then
		return nil
	end
	local exportTable = {
		version = state.version or 1,
		modules = state.modules,
	}
	local ok, encoded = Utils.SafeCall("SettingsPersistence:EncodeStateJSON", json.encode, exportTable)
	if not ok or type(encoded) ~= "string" then
		return nil
	end
	return encoded
end

function SettingsPersistence:DecodeAndSanitizeJSON(jsonString, fieldMaps, baseState)
	if type(jsonString) ~= "string" or jsonString == "" then
		return nil, "empty_payload"
	end
	if #jsonString > MAX_IMPORT_BYTES then
		return nil, "payload_too_large"
	end

	local decoded, _, decodeErr = json.decode(jsonString)
	if type(decoded) ~= "table" or type(decoded.modules) ~= "table" then
		return nil, "invalid_json:" .. tostring(decodeErr or "missing_modules")
	end

	local usedHotkeys = {}
	for moduleId, fieldMap in pairs(fieldMaps) do
		local incomingMod = decoded.modules[moduleId]
		if type(incomingMod) == "table" then
			for key, fieldDef in pairs(fieldMap) do
				if incomingMod[key] ~= nil then
					local sanitized, valid = Utils.SanitizeFieldValue(fieldDef, incomingMod[key])
					if valid then
						if fieldDef.type == "hotkey" and sanitized ~= "NONE" then
							if usedHotkeys[sanitized] then
								sanitized = "NONE"
							else
								usedHotkeys[sanitized] = moduleId .. "." .. key
							end
						end
						baseState.modules[moduleId][key] = sanitized
					end
				end
			end
		end
	end

	return baseState, "imported"
end

function SettingsPersistence:SaveLocalConvar(playerID, state)
	if not self:CanUseLocalConvar(playerID) then
		return false
	end
	local payload = self:EncodeStateJSON(state)
	if not payload or #payload > MAX_IMPORT_BYTES then
		return false
	end
	local encoded = Utils.Base64Encode(payload)
	if Convars and Convars.SetStr then
		Convars:SetStr(CONVAR_LOCAL_CONFIG, encoded)
		return true
	end
	return false
end

function SettingsPersistence:ReadLocalConvarJSON(playerID)
	if not self:CanUseLocalConvar(playerID) or not (Convars and Convars.GetStr) then
		return nil
	end
	local raw = Convars:GetStr(CONVAR_LOCAL_CONFIG)
	if type(raw) ~= "string" or raw == "" then
		return nil
	end
	local decoded = Utils.Base64Decode(raw)
	if type(decoded) ~= "string" or decoded == "" then
		return nil
	end
	return decoded
end

function SettingsPersistence:SaveToCloud(playerID, state, callback)
	if not self:IsCloudConfigured() then
		if callback then
			callback(false, "cloud_not_configured")
		end
		return false
	end
	local accountId = PlayerResource:GetSteamAccountID(playerID)
	if not accountId or accountId == 0 then
		if callback then
			callback(false, "invalid_steam_account")
		end
		return false
	end
	local body = self:EncodeStateJSON(state)
	if not body then
		if callback then
			callback(false, "encode_failed")
		end
		return false
	end

	local url = string.format("%s/players/%d/settings", self._cloudEndpoint, accountId)
	local req = CreateHTTPRequestScriptVM("POST", url)
	req:SetHTTPRequestAbsoluteTimeoutMS(5000)
	req:SetHTTPRequestHeaderValue("Content-Type", "application/json")
	if IsDedicatedServer() then
		req:SetHTTPRequestHeaderValue("X-Dedicated-Server-Key", GetDedicatedServerKeyV3(CLOUD_VERSION_KEY))
	end
	req:SetHTTPRequestRawPostBody("application/json", body)
	req:Send(function(response)
		local ok = response and response.StatusCode >= 200 and response.StatusCode < 300
		if callback then
			callback(ok, ok and "saved" or ("http_" .. tostring(response and response.StatusCode or 0)))
		end
	end)
	return true
end

function SettingsPersistence:LoadFromCloud(playerID, onBodyLoaded)
	if not self:IsCloudConfigured() then
		return false
	end
	local accountId = PlayerResource:GetSteamAccountID(playerID)
	if not accountId or accountId == 0 then
		return false
	end

	local url = string.format("%s/players/%d/settings", self._cloudEndpoint, accountId)
	local req = CreateHTTPRequestScriptVM("GET", url)
	req:SetHTTPRequestAbsoluteTimeoutMS(5000)
	if IsDedicatedServer() then
		req:SetHTTPRequestHeaderValue("X-Dedicated-Server-Key", GetDedicatedServerKeyV3(CLOUD_VERSION_KEY))
	end
	req:Send(function(response)
		if response and response.StatusCode == 200 and type(response.Body) == "string" and response.Body ~= "" then
			if onBodyLoaded then
				onBodyLoaded(true, response.Body)
			end
		elseif onBodyLoaded then
			onBodyLoaded(false, "http_" .. tostring(response and response.StatusCode or 0))
		end
	end)
	return true
end

return SettingsPersistence
