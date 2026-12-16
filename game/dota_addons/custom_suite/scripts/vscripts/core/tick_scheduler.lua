-- game/dota_addons/custom_suite/scripts/vscripts/core/tick_scheduler.lua
-- Single SetThink multiplexer so modules never fight over GameMode thinkers.

local Utils = require("core/utils")

local TickScheduler = {}
TickScheduler.__index = TickScheduler

local THINK_NAME = "CustomSuite_MainTick"
local BASE_STEP = 0.03 -- ~33 Hz base cadence

function TickScheduler.New()
	local self = setmetatable({}, TickScheduler)
	self._tasks = {}
	self._running = false
	self._entity = nil
	return self
end

function TickScheduler:Start(gameModeEntity)
	if self._running then
		return
	end
	if not gameModeEntity then
		Warning("[CustomSuite][TickScheduler] Start called without valid GameMode entity.\n")
		return
	end
	self._entity = gameModeEntity
	self._running = true
	gameModeEntity:SetThink("OnThink", self, THINK_NAME, BASE_STEP)
end

function TickScheduler:Stop()
	if not self._running then
		return
	end
	self._running = false
	if self._entity and IsValidEntity(self._entity) then
		self._entity:StopThink(THINK_NAME)
	end
	self._entity = nil
end

function TickScheduler:RegisterTask(taskId, intervalSeconds, runWhilePaused, callback)
	if type(taskId) ~= "string" or taskId == "" or type(callback) ~= "function" then
		return false
	end
	local interval = Utils.Clamp(tonumber(intervalSeconds) or BASE_STEP, 0.03, 60.0)
	self._tasks[taskId] = {
		id = taskId,
		interval = interval,
		runWhilePaused = runWhilePaused == true,
		callback = callback,
		nextRun = 0,
		lastRun = 0,
	}
	return true
end

function TickScheduler:UnregisterTask(taskId)
	self._tasks[taskId] = nil
end

function TickScheduler:OnThink()
	if not self._running then
		return nil
	end

	local now = GameRules:GetGameTime()
	local isPaused = GameRules:IsGamePaused()

	for taskId, task in pairs(self._tasks) do
		if (not isPaused or task.runWhilePaused) and now >= task.nextRun then
			local dt = (task.lastRun > 0) and math.max(0, now - task.lastRun) or task.interval
			task.lastRun = now
			task.nextRun = now + task.interval
			Utils.SafeCall("Tick:" .. taskId, task.callback, now, dt)
		end
	end

	return BASE_STEP
end

return TickScheduler
