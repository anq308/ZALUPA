// content/dota_addons/custom_suite/panorama/scripts/custom_game/core/client_infra.js
// Client infrastructure: NetTable type coercions, EventBus, shared MouseCallback
// multiplexer, and compact HUD status badge renderer.

"use strict";

(function () {
	const uiConfig = GameUI.CustomUIConfig();
	if (uiConfig.CustomSuite && typeof uiConfig.CustomSuite.Destroy === "function") {
		uiConfig.CustomSuite.Destroy();
	}

	function toArray(raw) {
		if (!raw) {
			return [];
		}
		if (Array.isArray(raw)) {
			return raw.slice();
		}
		if (typeof raw !== "object") {
			return [];
		}
		const keys = Object.keys(raw).sort((a, b) => {
			const na = Number(a);
			const nb = Number(b);
			if (!isNaN(na) && !isNaN(nb)) {
				return na - nb;
			}
			return a < b ? -1 : a > b ? 1 : 0;
		});
		const result = [];
		for (let i = 0; i < keys.length; i++) {
			result.push(raw[keys[i]]);
		}
		return result;
	}

	function toBool(value, fallback) {
		if (typeof value === "boolean") {
			return value;
		}
		if (typeof value === "number") {
			return value !== 0;
		}
		if (typeof value === "string") {
			const lower = value.toLowerCase();
			if (lower === "true" || lower === "1") {
				return true;
			}
			if (lower === "false" || lower === "0") {
				return false;
			}
		}
		return Boolean(fallback);
	}

	function clamp(val, min, max) {
		if (typeof val !== "number" || !isFinite(val)) {
			return min;
		}
		if (val < min) {
			return min;
		}
		if (val > max) {
			return max;
		}
		return val;
	}

	const eventListeners = {};
	let nextEventToken = 1;

	const EventBus = {
		On(eventName, ownerId, callback) {
			if (typeof eventName !== "string" || typeof callback !== "function") {
				return 0;
			}
			if (!eventListeners[eventName]) {
				eventListeners[eventName] = [];
			}
			const token = nextEventToken++;
			eventListeners[eventName].push({
				id: token,
				owner: String(ownerId || "anonymous"),
				callback,
			});
			return token;
		},

		Off(eventName, token) {
			const list = eventListeners[eventName];
			if (!list) {
				return;
			}
			for (let i = list.length - 1; i >= 0; i--) {
				if (list[i].id === token) {
					list.splice(i, 1);
				}
			}
		},

		OffOwner(ownerId) {
			const key = String(ownerId);
			const names = Object.keys(eventListeners);
			for (let i = 0; i < names.length; i++) {
				const list = eventListeners[names[i]];
				for (let j = list.length - 1; j >= 0; j--) {
					if (list[j].owner === key) {
						list.splice(j, 1);
					}
				}
			}
		},

		Emit(eventName, payload) {
			const list = eventListeners[eventName];
			if (!list || list.length === 0) {
				return;
			}
			const snapshot = list.slice();
			for (let i = 0; i < snapshot.length; i++) {
				try {
					snapshot[i].callback(payload);
				} catch (err) {
					$.Warning("[CustomSuite][EventBus:" + eventName + ":" + snapshot[i].owner + "] " + err);
				}
			}
		},
	};

	const mouseHandlers = [];
	let mouseCallbackInstalled = false;

	const Input = {
		Install() {
			if (mouseCallbackInstalled) {
				return;
			}
			mouseCallbackInstalled = true;
			GameUI.SetMouseCallback((eventName, value) => {
				for (let i = 0; i < mouseHandlers.length; i++) {
					const entry = mouseHandlers[i];
					try {
						if (entry.callback(eventName, value) === true) {
							return true;
						}
					} catch (err) {
						$.Warning("[CustomSuite][MouseHandler:" + entry.id + "] " + err);
					}
				}
				return false;
			});
		},

		RegisterMouseHandler(moduleId, priority, callback) {
			if (typeof moduleId !== "string" || typeof callback !== "function") {
				return;
			}
			this.UnregisterMouseHandler(moduleId);
			mouseHandlers.push({
				id: moduleId,
				priority: typeof priority === "number" ? priority : 100,
				callback,
			});
			mouseHandlers.sort((a, b) => {
				if (a.priority === b.priority) {
					return a.id < b.id ? -1 : a.id > b.id ? 1 : 0;
				}
				return a.priority - b.priority;
			});
			this.Install();
		},

		UnregisterMouseHandler(moduleId) {
			for (let i = mouseHandlers.length - 1; i >= 0; i--) {
				if (mouseHandlers[i].id === moduleId) {
					mouseHandlers.splice(i, 1);
				}
			}
		},
	};

	const statusBadges = {};
	const StatusHud = {
		SetBadge(moduleId, text) {
			if (!moduleId) {
				return;
			}
			if (!text) {
				this.ClearBadge(moduleId);
				return;
			}
			statusBadges[moduleId] = String(text);
			this.Render();
		},

		ClearBadge(moduleId) {
			if (statusBadges[moduleId] !== undefined) {
				delete statusBadges[moduleId];
				this.Render();
			}
		},

		Render() {
			const root = $.GetContextPanel();
			if (!root || !root.IsValid()) {
				return;
			}
			const bar = root.FindChildTraverse("CsStatusBar");
			if (!bar) {
				return;
			}
			const suite = GameUI.CustomUIConfig().CustomSuite;
			const coreSettings = suite && suite.Store ? suite.Store.GetModuleSettings("core") : null;
			const showHud = coreSettings ? toBool(coreSettings.show_status_hud, true) : true;
			bar.SetHasClass("CsHidden", !showHud);
			bar.RemoveAndDeleteChildren();
			if (!showHud) {
				return;
			}
			const ids = Object.keys(statusBadges).sort();
			for (let i = 0; i < ids.length; i++) {
				const badge = $.CreatePanel("Panel", bar, "CsBadge_" + ids[i]);
				badge.BLoadLayoutSnippet("SnippetStatusBadge");
				const label = badge.FindChildTraverse("BadgeText");
				if (label) {
					label.text = statusBadges[ids[i]];
				}
			}
		},
	};

	uiConfig.CustomSuite = {
		Net: { toArray, toBool, clamp },
		EventBus,
		Input,
		StatusHud,
		Store: null,
		Modules: null,
		RPC: null,
		Hotkeys: null,
		MenuControls: null,
		Menu: null,
		PlaySound: () => {},
		Destroy: () => {},
	};
})();
