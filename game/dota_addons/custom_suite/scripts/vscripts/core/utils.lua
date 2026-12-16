-- game/dota_addons/custom_suite/scripts/vscripts/core/utils.lua
-- Shared utilities, defensive type checks, schema sanitization and fault isolation.

local Utils = {}

-- Allowed Source 2 Panorama key names for hotkey bindings.
Utils.VALID_HOTKEYS = {
	NONE = true,
	F1 = true, F2 = true, F3 = true, F4 = true, F5 = true, F6 = true,
	F7 = true, F8 = true, F9 = true, F10 = true, F11 = true, F12 = true,
	INSERT = true, HOME = true, END = true, PGUP = true, PGDN = true,
	BACKSPACE = true, CAPSLOCK = true, TAB = true, SPACE = true,
	MINUS = true, EQUAL = true, LBRACKET = true, RBRACKET = true,
	SEMICOLON = true, APOSTROPHE = true, COMMA = true, PERIOD = true, SLASH = true,
	KP_0 = true, KP_1 = true, KP_2 = true, KP_3 = true, KP_4 = true,
	KP_5 = true, KP_6 = true, KP_7 = true, KP_8 = true, KP_9 = true,
	KP_PLUS = true, KP_MINUS = true, KP_MULTIPLY = true, KP_DIVIDE = true,
	MOUSE4 = true, MOUSE5 = true,
	A = true, B = true, C = true, D = true, E = true, F = true, G = true,
	H = true, I = true, J = true, K = true, L = true, M = true, N = true,
	O = true, P = true, Q = true, R = true, S = true, T = true, U = true,
	V = true, W = true, X = true, Y = true, Z = true,
	["0"] = true, ["1"] = true, ["2"] = true, ["3"] = true, ["4"] = true,
	["5"] = true, ["6"] = true, ["7"] = true, ["8"] = true, ["9"] = true,
}

function Utils.IsFiniteNumber(value)
	return type(value) == "number" and value == value and value ~= math.huge and value ~= -math.huge
end

function Utils.Clamp(value, minVal, maxVal)
	if not Utils.IsFiniteNumber(value) then
		return minVal
	end
	if value < minVal then
		return minVal
	end
	if value > maxVal then
		return maxVal
	end
	return value
end

function Utils.RoundToStep(value, step, minVal)
	if not Utils.IsFiniteNumber(step) or step <= 0 then
		return value
	end
	local base = Utils.IsFiniteNumber(minVal) and minVal or 0
	local steps = math.floor(((value - base) / step) + 0.5)
	return base + (steps * step)
end

function Utils.ToBool(value, fallback)
	if type(value) == "boolean" then
		return value
	end
	if type(value) == "number" then
		return value ~= 0
	end
	if type(value) == "string" then
		local lower = string.lower(value)
		if lower == "true" or lower == "1" then
			return true
		elseif lower == "false" or lower == "0" then
			return false
		end
	end
	return fallback == true
end

function Utils.DeepCopy(orig, seen)
	if type(orig) ~= "table" then
		return orig
	end
	seen = seen or {}
	if seen[orig] then
		return seen[orig]
	end
	local copy = {}
	seen[orig] = copy
	for k, v in pairs(orig) do
		copy[Utils.DeepCopy(k, seen)] = Utils.DeepCopy(v, seen)
	end
	return copy
end

function Utils.SafeCall(tag, fn, ...)
	if type(fn) ~= "function" then
		return false, "not a function"
	end
	local args = { ... }
	local argCount = select("#", ...)
	local ok, result = xpcall(function()
		return fn(unpack(args, 1, argCount))
	end, function(err)
		local trace = debug and debug.traceback and debug.traceback(tostring(err), 2) or tostring(err)
		Warning(string.format("[CustomSuite][%s] Error: %s\n", tostring(tag), trace))
		return trace
	end)
	return ok, result
end

function Utils.NormalizeHotkey(rawKey, fallback)
	if type(rawKey) ~= "string" then
		return fallback or "NONE"
	end
	local upper = string.upper((string.gsub(rawKey, "^%s*(.-)%s*$", "%1")))
	if Utils.VALID_HOTKEYS[upper] then
		return upper
	end
	return fallback or "NONE"
end

function Utils.SanitizeFieldValue(fieldDef, rawValue)
	if type(fieldDef) ~= "table" then
		return nil, false
	end

	local ftype = fieldDef.type
	if ftype == "bool" then
		if rawValue == nil then
			return Utils.ToBool(fieldDef.default, false), true
		end
		return Utils.ToBool(rawValue, Utils.ToBool(fieldDef.default, false)), true

	elseif ftype == "number" then
		local num = tonumber(rawValue)
		if not Utils.IsFiniteNumber(num) then
			num = tonumber(fieldDef.default) or 0
		end
		local minVal = Utils.IsFiniteNumber(fieldDef.min) and fieldDef.min or -1e9
		local maxVal = Utils.IsFiniteNumber(fieldDef.max) and fieldDef.max or 1e9
		num = Utils.Clamp(num, minVal, maxVal)
		if Utils.IsFiniteNumber(fieldDef.step) and fieldDef.step > 0 then
			num = Utils.Clamp(Utils.RoundToStep(num, fieldDef.step, minVal), minVal, maxVal)
		end
		return num, true

	elseif ftype == "select" then
		local strVal = tostring(rawValue or "")
		if type(fieldDef.options) == "table" then
			for _, opt in ipairs(fieldDef.options) do
				if tostring(opt.id) == strVal then
					return strVal, true
				end
			end
		end
		return tostring(fieldDef.default or ""), true

	elseif ftype == "hotkey" then
		return Utils.NormalizeHotkey(rawValue, fieldDef.default or "NONE"), true
	end

	return fieldDef.default, false
end

-- Convert Lua values into deterministic CustomNetTable-safe primitives.
-- Note: Source 2 networks booleans as 1/0 in CustomNetTables; explicit encoding avoids ambiguity.
function Utils.EncodeForNetTable(value)
	local t = type(value)
	if t == "boolean" then
		return value and 1 or 0
	elseif t == "number" then
		if not Utils.IsFiniteNumber(value) then
			return 0
		end
		return value
	elseif t == "string" then
		return value
	elseif t == "table" then
		local out = {}
		for k, v in pairs(value) do
			if type(k) == "string" or type(k) == "number" then
				local encoded = Utils.EncodeForNetTable(v)
				if encoded ~= nil then
					out[k] = encoded
				end
			end
		end
		return out
	end
	return nil
end

function Utils.GetPlayerKey(playerID)
	return "p_" .. tostring(playerID)
end

-- URL-safe Base64 encoding/decoding so archived Convar strings contain only
-- [A-Za-z0-9_-] and cannot break Source 2 machine_convars.vcfg quote parsing.
local B64_ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"
local B64_DECODE = {}
for i = 1, #B64_ALPHABET do
	B64_DECODE[string.byte(B64_ALPHABET, i)] = i - 1
end

function Utils.Base64Encode(data)
	if type(data) ~= "string" or data == "" then
		return ""
	end
	local out = {}
	local len = #data
	local i = 1
	while i <= len do
		local b1 = string.byte(data, i) or 0
		local b2 = string.byte(data, i + 1)
		local b3 = string.byte(data, i + 2)

		local c1 = math.floor(b1 / 4)
		local c2 = ((b1 % 4) * 16) + math.floor((b2 or 0) / 16)
		out[#out + 1] = string.sub(B64_ALPHABET, c1 + 1, c1 + 1)
		out[#out + 1] = string.sub(B64_ALPHABET, c2 + 1, c2 + 1)

		if b2 ~= nil then
			local c3 = ((b2 % 16) * 4) + math.floor((b3 or 0) / 64)
			out[#out + 1] = string.sub(B64_ALPHABET, c3 + 1, c3 + 1)
			if b3 ~= nil then
				local c4 = b3 % 64
				out[#out + 1] = string.sub(B64_ALPHABET, c4 + 1, c4 + 1)
			end
		end
		i = i + 3
	end
	return table.concat(out)
end

function Utils.Base64Decode(encoded)
	if type(encoded) ~= "string" or encoded == "" then
		return ""
	end
	local out = {}
	local len = #encoded
	local i = 1
	while i <= len do
		local v1 = B64_DECODE[string.byte(encoded, i)]
		local v2 = B64_DECODE[string.byte(encoded, i + 1)]
		local v3 = (i + 2 <= len) and B64_DECODE[string.byte(encoded, i + 2)] or nil
		local v4 = (i + 3 <= len) and B64_DECODE[string.byte(encoded, i + 3)] or nil

		if v1 == nil or v2 == nil then
			return nil
		end

		local b1 = (v1 * 4) + math.floor(v2 / 16)
		out[#out + 1] = string.char(b1)

		if v3 ~= nil then
			local b2 = ((v2 % 16) * 16) + math.floor(v3 / 4)
			out[#out + 1] = string.char(b2)
			if v4 ~= nil then
				local b3 = ((v3 % 4) * 64) + v4
				out[#out + 1] = string.char(b3)
			end
		end
		i = i + 4
	end
	return table.concat(out)
end

return Utils
