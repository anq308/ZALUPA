-- game/dota_addons/custom_suite/scripts/vscripts/addon_game_mode.lua
-- Dota 2 Workshop Tools entry point for CustomSuite custom game addon.

local Bootstrap = require("core/bootstrap")
local CameraControlModule = require("modules/camera_control")

local REGISTERED_MODULES = {
	CameraControlModule,
}

if CustomSuiteAddon == nil then
	CustomSuiteAddon = class({})
end

function Precache(context)
	for _, mod in ipairs(REGISTERED_MODULES) do
		if type(mod.OnPrecache) == "function" then
			mod:OnPrecache(context)
		end
	end
end

function Activate()
	-- Clean shutdown on Workshop Tools script_reload to prevent duplicate listeners.
	if _G.CustomSuiteRuntime then
		_G.CustomSuiteRuntime:Shutdown()
		_G.CustomSuiteRuntime = nil
	end

	local suite = Bootstrap.New({
		-- Optional REST backend URL for cross-match persistence via CreateHTTPRequestScriptVM.
		-- Leave empty to use FCVAR_ARCHIVE local persistence + JSON Import/Export.
		cloudEndpoint = "",
	})

	for _, mod in ipairs(REGISTERED_MODULES) do
		suite:RegisterModule(mod)
	end

	suite:Start()
	_G.CustomSuiteRuntime = suite
	GameRules.CustomSuite = suite
end
