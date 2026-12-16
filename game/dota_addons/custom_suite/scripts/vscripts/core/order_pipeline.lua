-- game/dota_addons/custom_suite/scripts/vscripts/core/order_pipeline.lua
-- Single CDOTABaseGameMode:SetExecuteOrderFilter multiplexer for multi-module compatibility.
-- Prevents future modules (Dodger, Last-Hit, Combo, CreepBlocker) from overwriting each other.

local Utils = require("core/utils")

local OrderPipeline = {}
OrderPipeline.__index = OrderPipeline

function OrderPipeline.New()
	local self = setmetatable({}, OrderPipeline)
	self._filters = {}
	self._installed = false
	self._gameMode = nil
	return self
end

function OrderPipeline:Install(gameModeEntity)
	if self._installed then
		return
	end
	if not gameModeEntity then
		Warning("[CustomSuite][OrderPipeline] Install called without GameMode entity.\n")
		return
	end
	self._gameMode = gameModeEntity
	gameModeEntity:SetExecuteOrderFilter(function(context, filterTable)
		return context:Execute(filterTable)
	end, self)
	self._installed = true
end

function OrderPipeline:Uninstall()
	if not self._installed then
		return
	end
	if self._gameMode and IsValidEntity(self._gameMode) then
		self._gameMode:ClearExecuteOrderFilter()
	end
	self._installed = false
	self._gameMode = nil
end

-- Lower priority value runs earlier (e.g., 10 = Dodger, 50 = Combo, 100 = Observer).
function OrderPipeline:RegisterFilter(moduleId, priority, callback)
	if type(moduleId) ~= "string" or moduleId == "" or type(callback) ~= "function" then
		return false
	end
	self:UnregisterFilter(moduleId)
	table.insert(self._filters, {
		moduleId = moduleId,
		priority = tonumber(priority) or 100,
		callback = callback,
	})
	table.sort(self._filters, function(a, b)
		if a.priority == b.priority then
			return a.moduleId < b.moduleId
		end
		return a.priority < b.priority
	end)
	return true
end

function OrderPipeline:UnregisterFilter(moduleId)
	for i = #self._filters, 1, -1 do
		if self._filters[i].moduleId == moduleId then
			table.remove(self._filters, i)
		end
	end
end

function OrderPipeline:Execute(filterTable)
	if type(filterTable) ~= "table" then
		return true
	end
	for i = 1, #self._filters do
		local entry = self._filters[i]
		local ok, allow = Utils.SafeCall("OrderFilter:" .. entry.moduleId, entry.callback, filterTable)
		if ok and allow == false then
			return false
		end
	end
	return true
end

return OrderPipeline
