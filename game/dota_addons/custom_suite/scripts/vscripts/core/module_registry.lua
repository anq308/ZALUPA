-- game/dota_addons/custom_suite/scripts/vscripts/core/module_registry.lua
-- Modular lifecycle manager, cross-module compatibility checker (dependencies,
-- conflicts, default hotkey collisions), and NetTable manifest publisher.

local Utils = require("core/utils")

local ModuleRegistry = {}
ModuleRegistry.__index = ModuleRegistry

local NETTABLE_MODULES = "cs_modules"

function ModuleRegistry.New(context)
	local self = setmetatable({}, ModuleRegistry)
	self._ctx = context
	self._modules = {}
	self._order = {}
	self._initialized = {}
	self._compatReport = {
		ok = true,
		errors = {},
		warnings = {},
	}
	return self
end

function ModuleRegistry:Register(moduleDef)
	if type(moduleDef) ~= "table" or type(moduleDef.id) ~= "string" or moduleDef.id == "" then
		Warning("[CustomSuite][Registry] Attempted to register module with invalid id.\n")
		return false
	end
	if moduleDef.id == "core" then
		Warning("[CustomSuite][Registry] Module id 'core' is reserved.\n")
		return false
	end
	if self._modules[moduleDef.id] then
		Warning(string.format("[CustomSuite][Registry] Duplicate module id '%s' rejected.\n", moduleDef.id))
		return false
	end

	moduleDef.name = moduleDef.name or moduleDef.id
	moduleDef.category = moduleDef.category or "utility"
	moduleDef.order = tonumber(moduleDef.order) or 100
	moduleDef.version = moduleDef.version or "1.0.0"
	moduleDef.description = moduleDef.description or ""
	moduleDef.dependencies = type(moduleDef.dependencies) == "table" and moduleDef.dependencies or {}
	moduleDef.conflicts = type(moduleDef.conflicts) == "table" and moduleDef.conflicts or {}
	moduleDef.capabilities = type(moduleDef.capabilities) == "table" and moduleDef.capabilities or {}
	moduleDef.schema = type(moduleDef.schema) == "table" and moduleDef.schema or {
		id = moduleDef.id,
		name = moduleDef.name,
		category = moduleDef.category,
		order = moduleDef.order,
		version = moduleDef.version,
		description = moduleDef.description,
		fields = {},
	}
	moduleDef.schema.id = moduleDef.id
	moduleDef.schema.name = moduleDef.name
	moduleDef.schema.category = moduleDef.category
	moduleDef.schema.order = moduleDef.order
	moduleDef.schema.version = moduleDef.version
	moduleDef.schema.description = moduleDef.description

	self._modules[moduleDef.id] = moduleDef
	table.insert(self._order, moduleDef.id)

	if self._ctx and self._ctx.settings then
		self._ctx.settings:RegisterSchema(moduleDef.schema)
	end

	return true
end

function ModuleRegistry:Get(moduleId)
	return self._modules[moduleId]
end

function ModuleRegistry:GetAll()
	return self._modules
end

function ModuleRegistry:GetCompatibilityReport()
	return self._compatReport
end

-- Verifies dependencies, explicit conflicts, exclusive capabilities and default hotkey collisions.
function ModuleRegistry:VerifyCompatibility()
	local errors = {}
	local warnings = {}
	local defaultHotkeys = {}
	local exclusiveCapabilities = {}

	-- Seed default hotkeys from core schema first.
	local coreSchema = self._ctx.settings:GetSchema("core")
	if coreSchema and type(coreSchema.fields) == "table" then
		for _, field in ipairs(coreSchema.fields) do
			if field.type == "hotkey" then
				local normalized = Utils.NormalizeHotkey(field.default, "NONE")
				if normalized ~= "NONE" then
					defaultHotkeys[normalized] = "core." .. tostring(field.key)
				end
			end
		end
	end

	for _, id in ipairs(self._order) do
		local mod = self._modules[id]

		-- 1. Dependencies check.
		for _, depId in ipairs(mod.dependencies) do
			if depId ~= "core" and not self._modules[depId] then
				table.insert(errors, string.format("Module '%s' requires missing dependency '%s'", id, tostring(depId)))
			end
		end

		-- 2. Explicit conflicts check.
		for _, conflictId in ipairs(mod.conflicts) do
			if self._modules[conflictId] then
				table.insert(errors, string.format("Module '%s' conflicts with active module '%s'", id, tostring(conflictId)))
			end
		end

		-- 3. Exclusive capability ownership check (e.g., two camera controllers).
		for _, cap in ipairs(mod.capabilities) do
			if type(cap) == "string" and string.sub(cap, 1, 10) == "exclusive:" then
				if exclusiveCapabilities[cap] then
					table.insert(errors, string.format(
						"Exclusive capability '%s' claimed by both '%s' and '%s'",
						cap, exclusiveCapabilities[cap], id
					))
				else
					exclusiveCapabilities[cap] = id
				end
			end
		end

		-- 4. Schema field integrity & default hotkey collision check.
		local seenKeys = {}
		if type(mod.schema.fields) == "table" then
			for _, field in ipairs(mod.schema.fields) do
				if type(field.key) ~= "string" or field.key == "" then
					table.insert(errors, string.format("Module '%s' has a schema field without a valid key", id))
				elseif seenKeys[field.key] then
					table.insert(errors, string.format("Module '%s' has duplicate field key '%s'", id, field.key))
				else
					seenKeys[field.key] = true
				end

				if field.type == "number" then
					if Utils.IsFiniteNumber(field.min) and Utils.IsFiniteNumber(field.max) and field.min > field.max then
						table.insert(errors, string.format("Module '%s.%s' has min > max", id, tostring(field.key)))
					end
				elseif field.type == "hotkey" then
					local keyName = Utils.NormalizeHotkey(field.default, "NONE")
					if keyName ~= "NONE" then
						if defaultHotkeys[keyName] then
							table.insert(warnings, string.format(
								"Default hotkey '%s' collision between '%s' and '%s.%s'",
								keyName, defaultHotkeys[keyName], id, tostring(field.key)
							))
						else
							defaultHotkeys[keyName] = id .. "." .. tostring(field.key)
						end
					end
				end
			end
		end
	end

	-- 5. Cycle detection & topological order computation.
	local resolvedOrder, cycleErr = self:_ComputeInitOrder()
	if cycleErr then
		table.insert(errors, cycleErr)
	end

	self._compatReport = {
		ok = (#errors == 0),
		errors = errors,
		warnings = warnings,
		initOrder = resolvedOrder or self._order,
	}

	for _, w in ipairs(warnings) do
		Warning("[CustomSuite][Compat][WARN] " .. w .. "\n")
	end
	for _, e in ipairs(errors) do
		Warning("[CustomSuite][Compat][ERROR] " .. e .. "\n")
	end

	return self._compatReport
end

function ModuleRegistry:_ComputeInitOrder()
	local state = {} -- 0/nil = unvisited, 1 = visiting, 2 = visited
	local sorted = {}
	local cycleError = nil

	local function visit(id)
		if cycleError then
			return
		end
		if state[id] == 1 then
			cycleError = "Circular module dependency detected involving '" .. tostring(id) .. "'"
			return
		end
		if state[id] == 2 then
			return
		end
		state[id] = 1
		local mod = self._modules[id]
		if mod then
			for _, depId in ipairs(mod.dependencies) do
				if depId ~= "core" and self._modules[depId] then
					visit(depId)
				end
			end
		end
		state[id] = 2
		table.insert(sorted, id)
	end

	for _, id in ipairs(self._order) do
		visit(id)
	end

	if cycleError then
		return nil, cycleError
	end
	return sorted, nil
end

function ModuleRegistry:PublishManifest()
	local entries = {}

	-- Always include core as entry #1 for the unified Panorama menu.
	local coreSchema = self._ctx.settings:GetSchema("core")
	if coreSchema then
		table.insert(entries, coreSchema)
	end

	local sortedIds = {}
	for _, id in ipairs(self._order) do
		table.insert(sortedIds, id)
	end
	table.sort(sortedIds, function(a, b)
		local ma = self._modules[a]
		local mb = self._modules[b]
		if ma.order == mb.order then
			return ma.id < mb.id
		end
		return ma.order < mb.order
	end)

	for _, id in ipairs(sortedIds) do
		local mod = self._modules[id]
		local manifestEntry = Utils.DeepCopy(mod.schema)
		manifestEntry.dependencies = Utils.DeepCopy(mod.dependencies)
		manifestEntry.conflicts = Utils.DeepCopy(mod.conflicts)
		manifestEntry.capabilities = Utils.DeepCopy(mod.capabilities)
		table.insert(entries, manifestEntry)
	end

	CustomNetTables:SetTableValue(NETTABLE_MODULES, "manifest", Utils.EncodeForNetTable({
		version = 1,
		compatOk = self._compatReport.ok,
		compatWarnings = self._compatReport.warnings,
		compatErrors = self._compatReport.errors,
		modules = entries,
	}))
end

function ModuleRegistry:InitAll()
	local report = self:VerifyCompatibility()
	self:PublishManifest()

	if not report.ok then
		Warning("[CustomSuite][Registry] Compatibility errors found; aborting unsafe module initialization.\n")
		return false, report
	end

	for _, id in ipairs(report.initOrder) do
		local mod = self._modules[id]
		if mod and not self._initialized[id] then
			if type(mod.OnInit) == "function" then
				local ok = Utils.SafeCall("Module:OnInit:" .. id, mod.OnInit, mod, self._ctx)
				if ok then
					self._initialized[id] = true
				end
			else
				self._initialized[id] = true
			end
		end
	end

	return true, report
end

function ModuleRegistry:NotifyPlayerConnected(playerID)
	for _, id in ipairs(self._compatReport.initOrder or self._order) do
		local mod = self._modules[id]
		if mod and self._initialized[id] and type(mod.OnPlayerConnected) == "function" then
			Utils.SafeCall("Module:OnPlayerConnected:" .. id, mod.OnPlayerConnected, mod, playerID)
		end
	end
end

function ModuleRegistry:NotifyHeroSpawned(playerID, hero)
	for _, id in ipairs(self._compatReport.initOrder or self._order) do
		local mod = self._modules[id]
		if mod and self._initialized[id] and type(mod.OnHeroSpawned) == "function" then
			Utils.SafeCall("Module:OnHeroSpawned:" .. id, mod.OnHeroSpawned, mod, playerID, hero)
		end
	end
end

function ModuleRegistry:DispatchClientAction(playerID, moduleId, action, payload)
	local mod = self._modules[moduleId]
	if not mod or not self._initialized[moduleId] then
		return false, "module_not_active"
	end
	if type(mod.OnClientAction) ~= "function" then
		return false, "no_action_handler"
	end
	local ok, result = Utils.SafeCall("Module:OnClientAction:" .. moduleId, mod.OnClientAction, mod, playerID, action, payload)
	return ok, result
end

function ModuleRegistry:ShutdownAll()
	local order = self._compatReport.initOrder or self._order
	for i = #order, 1, -1 do
		local id = order[i]
		local mod = self._modules[id]
		if mod and self._initialized[id] then
			if type(mod.OnShutdown) == "function" then
				Utils.SafeCall("Module:OnShutdown:" .. id, mod.OnShutdown, mod)
			end
			if self._ctx.eventBus then
				self._ctx.eventBus:UnsubscribeOwner(id)
			end
			if self._ctx.scheduler then
				self._ctx.scheduler:UnregisterTask(id)
			end
			if self._ctx.orderPipeline then
				self._ctx.orderPipeline:UnregisterFilter(id)
			end
			self._initialized[id] = nil
		end
	end
end

return ModuleRegistry
