-- game/dota_addons/custom_suite/scripts/vscripts/core/event_bus.lua
-- Decoupled server-side publish/subscribe event bus for inter-module communication.

local Utils = require("core/utils")

local EventBus = {}
EventBus.__index = EventBus

function EventBus.New()
	local self = setmetatable({}, EventBus)
	self._listeners = {}
	self._nextId = 1
	return self
end

function EventBus:Subscribe(eventName, ownerId, callback)
	if type(eventName) ~= "string" or eventName == "" or type(callback) ~= "function" then
		return nil
	end
	local list = self._listeners[eventName]
	if not list then
		list = {}
		self._listeners[eventName] = list
	end
	local token = self._nextId
	self._nextId = self._nextId + 1
	table.insert(list, {
		id = token,
		owner = tostring(ownerId or "anonymous"),
		callback = callback,
	})
	return token
end

function EventBus:Unsubscribe(eventName, token)
	local list = self._listeners[eventName]
	if not list then
		return false
	end
	for i = #list, 1, -1 do
		if list[i].id == token then
			table.remove(list, i)
			return true
		end
	end
	return false
end

function EventBus:UnsubscribeOwner(ownerId)
	local key = tostring(ownerId)
	for _, list in pairs(self._listeners) do
		for i = #list, 1, -1 do
			if list[i].owner == key then
				table.remove(list, i)
			end
		end
	end
end

function EventBus:Emit(eventName, payload)
	local list = self._listeners[eventName]
	if not list or #list == 0 then
		return 0
	end
	-- Snapshot to allow safe unsubscribe during callback execution.
	local snapshot = {}
	for i = 1, #list do
		snapshot[i] = list[i]
	end
	local invoked = 0
	for i = 1, #snapshot do
		local entry = snapshot[i]
		local ok = Utils.SafeCall("EventBus:" .. eventName .. ":" .. entry.owner, entry.callback, payload)
		if ok then
			invoked = invoked + 1
		end
	end
	return invoked
end

function EventBus:Clear()
	self._listeners = {}
end

return EventBus
