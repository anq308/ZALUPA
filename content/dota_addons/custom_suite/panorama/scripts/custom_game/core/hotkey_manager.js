// content/dota_addons/custom_suite/panorama/scripts/custom_game/core/hotkey_manager.js
// Dynamic Source 2 Panorama keybind manager (Game.CreateCustomKeyBind + Game.AddCommand).
// Supports press (+) and release (-), live rebinding without ghost triggers, and conflict checks.

"use strict";

(function () {
	const CustomSuite = GameUI.CustomUIConfig().CustomSuite;
	if (!CustomSuite) {
		$.Warning("[CustomSuite][HotkeyManager] client_core.js must be loaded first.");
		return;
	}

	// Mirrors Utils.VALID_HOTKEYS on server Lua 1-to-1.
	const KEY_OPTIONS = [
		"NONE",
		"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
		"INSERT", "HOME", "END", "PGUP", "PGDN", "BACKSPACE", "CAPSLOCK", "TAB", "SPACE",
		"MINUS", "EQUAL", "LBRACKET", "RBRACKET", "SEMICOLON", "APOSTROPHE", "COMMA", "PERIOD", "SLASH",
		"KP_0", "KP_1", "KP_2", "KP_3", "KP_4", "KP_5", "KP_6", "KP_7", "KP_8", "KP_9",
		"KP_PLUS", "KP_MINUS", "KP_MULTIPLY", "KP_DIVIDE",
		"MOUSE4", "MOUSE5",
		"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
		"N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
		"0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
	];

	const VALID_KEY_SET = {};
	for (let i = 0; i < KEY_OPTIONS.length; i++) {
		VALID_KEY_SET[KEY_OPTIONS[i]] = true;
	}

	const actions = {};            // actionId -> { onPress, onRelease, description }
	const actionToKey = {};        // actionId -> keyName
	const keyToAction = {};        // keyName -> actionId
	const registeredPhysical = {}; // keyName -> true (bound once via Game.CreateCustomKeyBind)
	const sessionTag = String(Math.floor(Game.Time() * 1000)) + "_" + String(Game.GetLocalPlayerID());

	function sanitizeCommandToken(keyName) {
		return keyName.toLowerCase().replace(/[^a-z0-9_]/g, "_");
	}

	function ensurePhysicalKeyHooked(keyName) {
		if (registeredPhysical[keyName]) {
			return;
		}
		const cmdBase = "cs_hk_" + sanitizeCommandToken(keyName) + "_" + sessionTag;
		Game.CreateCustomKeyBind(keyName, "+" + cmdBase);

		Game.AddCommand("+" + cmdBase, () => {
			const actionId = keyToAction[keyName];
			if (!actionId) {
				return;
			}
			const handler = actions[actionId];
			if (handler && typeof handler.onPress === "function") {
				try {
					handler.onPress(keyName);
				} catch (err) {
					$.Warning("[CustomSuite][Hotkey:onPress:" + actionId + "] " + err);
				}
			}
		}, "CustomSuite hotkey press dispatcher for " + keyName, 0);

		Game.AddCommand("-" + cmdBase, () => {
			const actionId = keyToAction[keyName];
			if (!actionId) {
				return;
			}
			const handler = actions[actionId];
			if (handler && typeof handler.onRelease === "function") {
				try {
					handler.onRelease(keyName);
				} catch (err) {
					$.Warning("[CustomSuite][Hotkey:onRelease:" + actionId + "] " + err);
				}
			}
		}, "CustomSuite hotkey release dispatcher for " + keyName, 0);

		registeredPhysical[keyName] = true;
	}

	const HotkeyManager = {
		KEY_OPTIONS,

		IsValidKey(keyName) {
			return typeof keyName === "string" && VALID_KEY_SET[keyName.toUpperCase()] === true;
		},

		RegisterAction(actionId, callbacks) {
			if (typeof actionId !== "string" || !actionId) {
				return;
			}
			actions[actionId] = {
				onPress: callbacks && typeof callbacks.onPress === "function" ? callbacks.onPress : null,
				onRelease: callbacks && typeof callbacks.onRelease === "function" ? callbacks.onRelease : null,
				description: (callbacks && callbacks.description) || actionId,
			};
		},

		UnregisterAction(actionId) {
			this.Unbind(actionId);
			delete actions[actionId];
		},

		Unbind(actionId) {
			const prevKey = actionToKey[actionId];
			if (prevKey && keyToAction[prevKey] === actionId) {
				delete keyToAction[prevKey];
			}
			delete actionToKey[actionId];
		},

		Bind(actionId, rawKeyName) {
			const keyName = typeof rawKeyName === "string" ? rawKeyName.trim().toUpperCase() : "NONE";
			this.Unbind(actionId);

			if (!VALID_KEY_SET[keyName] || keyName === "NONE") {
				return { ok: true, key: "NONE" };
			}

			// Detect conflict if another action currently owns this physical key.
			const existingOwner = keyToAction[keyName];
			if (existingOwner && existingOwner !== actionId) {
				$.Warning("[CustomSuite][HotkeyManager] Conflict on key " + keyName + " between " + existingOwner + " and " + actionId);
				return { ok: false, conflict: existingOwner };
			}

			ensurePhysicalKeyHooked(keyName);
			actionToKey[actionId] = keyName;
			keyToAction[keyName] = actionId;
			return { ok: true, key: keyName };
		},

		GetBoundKey(actionId) {
			return actionToKey[actionId] || "NONE";
		},

		GetActiveCount() {
			return Object.keys(actionToKey).length;
		},

		SyncFromStore() {
			const manifest = CustomSuite.Store.manifest;
			const settings = CustomSuite.Store.settings;
			if (!manifest || !manifest.modules) {
				return;
			}

			// Rebuild active key map deterministically from authoritative server settings.
			const allActionIds = Object.keys(actionToKey);
			for (let i = 0; i < allActionIds.length; i++) {
				this.Unbind(allActionIds[i]);
			}

			for (let i = 0; i < manifest.modules.length; i++) {
				const schema = manifest.modules[i];
				const modSettings = settings[schema.id];
				if (!modSettings) {
					continue;
				}
				for (let j = 0; j < schema.fields.length; j++) {
					const field = schema.fields[j];
					if (field.type === "hotkey") {
						const actionId = schema.id + "." + field.key;
						const boundKey = modSettings[field.key] || field.default || "NONE";
						this.Bind(actionId, boundKey);
					}
				}
			}

			CustomSuite.EventBus.Emit("hotkeys:synced", {
				activeCount: this.GetActiveCount(),
			});
		},
	};

	CustomSuite.Hotkeys = HotkeyManager;

	CustomSuite.EventBus.On("settings:updated", "hotkey_manager", () => {
		HotkeyManager.SyncFromStore();
	});
})();
