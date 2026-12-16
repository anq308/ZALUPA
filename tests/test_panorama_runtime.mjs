// tests/test_panorama_runtime.mjs
// Isolated behavioral test harness emulating Source 2 Panorama JS APIs to verify
// client_core.js, hotkey_manager.js, menu_controller.js, and modules/camera_control.js.

import fs from "node:fs";
import path from "node:path";
import vm from "node:vm";
import assert from "node:assert/strict";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, "..");
const SCRIPTS_DIR = path.join(
	ROOT,
	"content/dota_addons/custom_suite/panorama/scripts/custom_game"
);

// Minimal Panorama Panel mock matching verified panels.d.ts surface.
class MockPanel {
	constructor(type, parent, id) {
		this.type = type;
		this.id = id || "";
		this.parent = parent || null;
		this.children = [];
		this.classes = new Set();
		this.events = {};
		this.text = "";
		this._selected = false;
		this._valid = true;
		this.value = 0;
		this.min = 0;
		this.max = 1;
		this.increment = 1;
		this.mousedown = false;
		this._options = new Map();
		this._selectedOptionId = null;
		if (parent) {
			parent.children.push(this);
		}
	}
	IsValid() { return this._valid; }
	AddClass(c) { this.classes.add(c); }
	RemoveClass(c) { this.classes.delete(c); }
	BHasClass(c) { return this.classes.has(c); }
	SetHasClass(c, active) { active ? this.classes.add(c) : this.classes.delete(c); }
	SetPanelEvent(ev, fn) { this.events[ev] = fn; }
	Trigger(ev) { if (this.events[ev]) this.events[ev](); }
	GetChild(idx) { return this.children[idx] || null; }
	RemoveAndDeleteChildren() {
		for (const c of this.children) c._valid = false;
		this.children = [];
	}
	DeleteAsync() { this._valid = false; }
	SelectAll() {}
	IsSelected() { return this._selected; }
	SetSelected(val) {
		if (this.type === "DropDown") {
			this._selectedOptionId = String(val);
			// Emulate Panorama's occasional oninputsubmit firing on programmatic SetSelected.
			if (this.events.oninputsubmit) this.events.oninputsubmit();
		} else {
			this._selected = Boolean(val);
		}
	}
	SetValueNoEvents(v) { this.value = v; }
	AddOption(lbl) { this._options.set(lbl.id, lbl); }
	RemoveAllOptions() { this._options.clear(); this._selectedOptionId = null; }
	HasOption(id) { return this._options.has(String(id)); }
	GetSelected() { return this._options.get(this._selectedOptionId) || null; }
	FindChildTraverse(id) {
		if (this.id === id) return this;
		for (const c of this.children) {
			const found = c.FindChildTraverse(id);
			if (found) return found;
		}
		return null;
	}
	BLoadLayoutSnippet(name) {
		if (name === "SnippetNavTab") {
			const btn = new MockPanel("Button", this, "");
			new MockPanel("Label", btn, "TabTitle");
			new MockPanel("Label", btn, "TabMeta");
			new MockPanel("Panel", btn, "TabStateDot");
			return true;
		}
		if (name === "SnippetControlToggle") {
			new MockPanel("Label", this, "ControlLabel");
			new MockPanel("Label", this, "ControlDesc");
			new MockPanel("ToggleButton", this, "ControlToggle");
			return true;
		}
		if (name === "SnippetControlSlider") {
			new MockPanel("Label", this, "ControlLabel");
			new MockPanel("Label", this, "ControlDesc");
			new MockPanel("Label", this, "ControlValue");
			new MockPanel("Label", this, "SliderMinLabel");
			new MockPanel("Label", this, "SliderMaxLabel");
			new MockPanel("Slider", this, "ControlSlider");
			return true;
		}
		if (name === "SnippetControlSelect") {
			new MockPanel("Label", this, "ControlLabel");
			new MockPanel("Label", this, "ControlDesc");
			new MockPanel("DropDown", this, "ControlDropDown");
			return true;
		}
		if (name === "SnippetControlHotkey") {
			new MockPanel("Label", this, "ControlLabel");
			new MockPanel("Label", this, "ControlDesc");
			new MockPanel("DropDown", this, "ControlHotkey");
			new MockPanel("Button", this, "ControlHotkeyClear");
			return true;
		}
		if (name === "SnippetStatusBadge") {
			new MockPanel("Label", this, "BadgeText");
			return true;
		}
		return false;
	}
}

// Build root HUD hierarchy matching custom_suite_hud.xml.
const rootPanel = new MockPanel("Panel", null, "Root");
for (const [type, id] of [
	["Button", "CsMenuToggleBtn"],
	["Label", "CsMenuToggleLabel"],
	["Panel", "CsStatusBar"],
	["Panel", "CsMenuWindow"],
	["Button", "CsCloseBtn"],
	["Panel", "CsNavList"],
	["Button", "CsProfilesTabBtn"],
	["Panel", "CsModuleView"],
	["Panel", "CsProfilePanel"],
	["Label", "CsModuleTitle"],
	["Label", "CsModuleVersion"],
	["Label", "CsModuleDesc"],
	["Button", "CsResetModuleBtn"],
	["Panel", "CsControlsList"],
	["Label", "CsCompatPill"],
	["Label", "CsFooterStats"],
	["Label", "CsPersistenceModeLabel"],
	["TextEntry", "CsProfileTextEntry"],
	["Button", "CsExportBtn"],
	["Button", "CsImportBtn"],
	["Button", "CsCloudSaveBtn"],
	["Button", "CsResetAllBtn"],
	["Panel", "CsToastContainer"],
]) {
	new MockPanel(type, rootPanel, id);
}
rootPanel.FindChildTraverse("CsMenuWindow").AddClass("CsHidden");

// Engine state trackers.
let nowTime = 1.0;
let nextScheduleId = 1;
const schedules = new Map();
const sentToServer = [];
const netTables = { cs_modules: {}, cs_settings: {}, cs_runtime: {} };
const netListeners = [];
const gameEventListeners = {};
const keyBinds = {};
const commands = {};
let mouseCallback = null;
const cameraState = {
	distance: 1134,
	pitchMin: 35,
	pitchMax: 60,
	yaw: 0,
	heightOffset: 0,
	terrainAdj: true,
	target: -1,
	movedToEntity: null,
};
let ctrlDown = false;
const warnings = [];
const uiConfig = {};

const sandbox = {
	Math, Object, Array, Number, String, Boolean, JSON, isNaN, isFinite,
	$: {
		GetContextPanel: () => rootPanel,
		CreatePanel: (type, parent, id) => new MockPanel(type, parent, id),
		Schedule: (delay, fn) => {
			const id = nextScheduleId++;
			schedules.set(id, { time: nowTime + delay, fn });
			return id;
		},
		CancelScheduled: (id) => { schedules.delete(id); },
		Msg: () => {},
		Warning: (msg) => warnings.push(String(msg)),
	},
	Game: {
		Time: () => nowTime,
		GetLocalPlayerID: () => 0,
		EmitSound: () => 1,
		CreateCustomKeyBind: (key, cmd) => { keyBinds[key] = cmd; },
		AddCommand: (cmd, cb) => { commands[cmd] = cb; },
	},
	GameUI: {
		CustomUIConfig: () => uiConfig,
		SetMouseCallback: (fn) => { mouseCallback = fn; },
		IsControlDown: () => ctrlDown,
		IsAltDown: () => false,
		IsShiftDown: () => false,
		SetCameraDistance: (d) => { cameraState.distance = d; },
		SetCameraPitchMin: (v) => { cameraState.pitchMin = v; },
		SetCameraPitchMax: (v) => { cameraState.pitchMax = v; },
		SetCameraYaw: (v) => { cameraState.yaw = v; },
		SetCameraLookAtPositionHeightOffset: (v) => { cameraState.heightOffset = v; },
		SetCameraTerrainAdjustmentEnabled: (v) => { cameraState.terrainAdj = v; },
		SetCameraTarget: (ent) => { cameraState.target = ent; },
		MoveCameraToEntity: (ent) => { cameraState.movedToEntity = ent; },
	},
	Players: {
		GetLocalPlayer: () => 0,
		IsValidPlayerID: (id) => id === 0,
		GetPlayerHeroEntityIndex: () => 42,
	},
	Entities: {
		IsAlive: (ent) => ent === 42,
	},
	CustomNetTables: {
		GetTableValue: (tbl, key) => (netTables[tbl] ? netTables[tbl][key] : null),
		SubscribeNetTableListener: (tbl, cb) => {
			netListeners.push({ tbl, cb });
			return netListeners.length;
		},
		UnsubscribeNetTableListener: () => {},
	},
	GameEvents: {
		SendCustomGameEventToServer: (name, data) => {
			sentToServer.push({ name, data });
		},
		Subscribe: (name, cb) => {
			gameEventListeners[name] = gameEventListeners[name] || [];
			gameEventListeners[name].push(cb);
			return gameEventListeners[name].length;
		},
		Unsubscribe: () => {},
	},
};

function advanceTime(dt) {
	nowTime += dt;
	const ready = [];
	for (const [id, entry] of schedules.entries()) {
		if (entry.time <= nowTime) {
			ready.push([id, entry.fn]);
		}
	}
	for (const [id, fn] of ready) {
		if (schedules.has(id)) {
			schedules.delete(id);
			fn();
		}
	}
}

function pushNetTable(tbl, key, value) {
	netTables[tbl][key] = value;
	for (const l of netListeners) {
		if (l.tbl === tbl) l.cb(tbl, key, value);
	}
}

function pressKey(key) {
	const cmd = keyBinds[key];
	assert.ok(cmd, `Expected keybind for ${key}`);
	commands[cmd]();
	const releaseCmd = "-" + cmd.slice(1);
	if (commands[releaseCmd]) commands[releaseCmd]();
}

// Load Panorama scripts in exact XML include order.
const ctx = vm.createContext(sandbox);
for (const rel of [
	"core/client_infra.js",
	"core/client_core.js",
	"core/hotkey_manager.js",
	"core/menu_controls.js",
	"core/menu_controller.js",
	"modules/camera_control.js",
]) {
	const full = path.join(SCRIPTS_DIR, rel);
	const code = fs.readFileSync(full, "utf8");
	vm.runInContext(code, ctx, { filename: full });
}

// Advance to trigger initial hydration.
advanceTime(0.1);
assert.ok(sentToServer.some((e) => e.name === "cs_request_sync"), "Must request initial sync");

// Simulate Lua 1-indexed NetTable payload (booleans encoded as 1/0, arrays as "1","2"...).
pushNetTable("cs_modules", "manifest", {
	version: 1,
	compatOk: 1,
	compatWarnings: {},
	compatErrors: {},
	modules: {
		"1": {
			id: "core",
			name: "Основные и меню",
			category: "system",
			order: 0,
			version: "1.0.0",
			description: "Core settings",
			fields: {
				"1": { key: "menu_toggle_key", type: "hotkey", label: "Menu", default: "F6" },
				"2": { key: "show_toggle_button", type: "bool", label: "Btn", default: 1 },
				"3": { key: "show_status_hud", type: "bool", label: "HUD", default: 1 },
				"4": { key: "play_ui_sounds", type: "bool", label: "Sounds", default: 1 },
			},
		},
		"2": {
			id: "camera_control",
			name: "Камера",
			category: "visual",
			order: 10,
			version: "1.0.0",
			description: "Camera module",
			fields: {
				"1": { key: "enabled", type: "bool", label: "Enabled", default: 1 },
				"2": { key: "distance", type: "number", label: "Distance", min: 900, max: 3000, step: 25, unit: " px", default: 1450 },
				"3": { key: "smooth_zoom", type: "bool", label: "Smooth", default: 1 },
				"4": { key: "smooth_speed", type: "number", label: "Speed", min: 2, max: 25, step: 1, default: 12 },
				"5": { key: "wheel_zoom_mode", type: "select", label: "Wheel", default: "ctrl", options: { "1": { id: "off", label: "Off" }, "2": { id: "ctrl", label: "Ctrl" } } },
				"6": { key: "wheel_step", type: "number", label: "Step", min: 25, max: 250, step: 25, default: 75 },
				"7": { key: "pitch_min", type: "number", label: "PMin", min: 20, max: 85, step: 1, default: 35 },
				"8": { key: "pitch_max", type: "number", label: "PMax", min: 25, max: 89, step: 1, default: 60 },
				"9": { key: "yaw", type: "number", label: "Yaw", min: -180, max: 180, step: 5, default: 0 },
				"10": { key: "height_offset", type: "number", label: "Height", min: -200, max: 400, step: 10, default: 0 },
				"11": { key: "terrain_adjustment", type: "bool", label: "Terrain", default: 1 },
				"12": { key: "hero_lock", type: "bool", label: "Lock", default: 0 },
				"13": { key: "center_on_respawn", type: "bool", label: "Center", default: 1 },
				"14": { key: "key_zoom_in", type: "hotkey", label: "Zoom In", default: "KP_PLUS" },
				"15": { key: "key_zoom_out", type: "hotkey", label: "Zoom Out", default: "KP_MINUS" },
				"16": { key: "key_reset", type: "hotkey", label: "Reset", default: "BACKSPACE" },
				"17": { key: "key_toggle_lock", type: "hotkey", label: "Lock Key", default: "F7" },
			},
		},
	},
});

const baseSettings = {
	revision: 1,
	cloudConfigured: 0,
	localConvarActive: 1,
	modules: {
		core: {
			menu_toggle_key: "F6",
			show_toggle_button: 1,
			show_status_hud: 1,
			play_ui_sounds: 1,
		},
		camera_control: {
			enabled: 1,
			distance: 1600,
			smooth_zoom: 1,
			smooth_speed: 12,
			wheel_zoom_mode: "ctrl",
			wheel_step: 100,
			pitch_min: 40,
			pitch_max: 65,
			yaw: 15,
			height_offset: 30,
			terrain_adjustment: 1,
			hero_lock: 0,
			center_on_respawn: 1,
			key_zoom_in: "KP_PLUS",
			key_zoom_out: "KP_MINUS",
			key_reset: "BACKSPACE",
			key_toggle_lock: "F7",
		},
	},
};
pushNetTable("cs_settings", "p_0", baseSettings);

// 1. Verify CameraControl applied initial settings.
advanceTime(0.05);
assert.equal(cameraState.distance, 1600, "Initial camera distance applied");
assert.equal(cameraState.pitchMin, 40);
assert.equal(cameraState.pitchMax, 65);
assert.equal(cameraState.yaw, 15);
assert.equal(cameraState.heightOffset, 30);
assert.equal(cameraState.target, -1);

// 2. Verify Hotkey F6 toggles menu open/close.
assert.equal(uiConfig.CustomSuite.Menu.IsOpen(), false);
pressKey("F6");
assert.equal(uiConfig.CustomSuite.Menu.IsOpen(), true, "F6 must open unified menu");

// 3. Verify mouse wheel does NOT zoom camera while menu is open.
ctrlDown = true;
assert.equal(mouseCallback("wheeled", -1), false, "Wheel must not hijack scrolling when menu is open");

// 4. Verify closing menu and Ctrl+Wheel zoom out smoothly interpolates & saves.
pressKey("F6");
assert.equal(uiConfig.CustomSuite.Menu.IsOpen(), false);
assert.equal(mouseCallback("wheeled", -1), true, "Ctrl+Wheel down consumed when menu closed");
for (let i = 0; i < 40; i++) advanceTime(0.02);
assert.ok(Math.abs(cameraState.distance - 1700) < 1.0, `Expected ~1700 after smooth zoom, got ${cameraState.distance}`);
assert.ok(
	sentToServer.some((e) => e.name === "cs_set_setting" && e.data.key === "distance" && e.data.value === 1700),
	"Debounced wheel zoom must persist to server"
);

// 5. Verify Hero Lock hotkey F7 locks onto hero 42 and unlocks cleanly.
pressKey("F7");
assert.equal(cameraState.target, 42, "F7 must lock camera onto hero entity 42");
pressKey("F7");
assert.equal(cameraState.target, -1, "Second F7 must clear camera lock to -1");

// 6. Verify hotkey rebind leaves ZERO ghost triggers on old key F6.
const rebindSettings = JSON.parse(JSON.stringify(baseSettings));
rebindSettings.revision = 2;
rebindSettings.modules.core.menu_toggle_key = "F8";
pushNetTable("cs_settings", "p_0", rebindSettings);
pressKey("F6");
assert.equal(uiConfig.CustomSuite.Menu.IsOpen(), false, "Old key F6 must not trigger menu after rebind to F8");
pressKey("F8");
assert.equal(uiConfig.CustomSuite.Menu.IsOpen(), true, "New key F8 must toggle menu");

// 7. Verify in-place slider sync does NOT recreate controls or bounce DropDown events.
uiConfig.CustomSuite.Menu.SelectTab("camera_control");
const sentBeforeSync = sentToServer.length;
const sliderPanel = rootPanel.FindChildTraverse("CsField_camera_control_distance").FindChildTraverse("ControlSlider");
const rev3 = JSON.parse(JSON.stringify(rebindSettings));
rev3.revision = 3;
rev3.modules.camera_control.distance = 1800;
pushNetTable("cs_settings", "p_0", rev3);
const sliderAfterSync = rootPanel.FindChildTraverse("CsField_camera_control_distance").FindChildTraverse("ControlSlider");
assert.equal(sliderPanel, sliderAfterSync, "In-place sync must preserve existing slider panel instance");
assert.equal(sliderAfterSync.value, 1800, "In-place sync must update slider value");
assert.equal(sentToServer.length, sentBeforeSync, "Programmatic DropDown sync must not bounce RPCs back to server");

// 8. Verify hero respawn centering event.
for (const cb of gameEventListeners["cs_hero_spawned"]) cb({ heroIndex: 42, isRespawn: 1 });
assert.equal(cameraState.movedToEntity, 42, "Respawn event must center camera on hero");

// 9. Verify disabling camera module restores Dota 2 defaults cleanly.
const disabledSettings = JSON.parse(JSON.stringify(rev3));
disabledSettings.revision = 4;
disabledSettings.modules.camera_control.enabled = 0;
pushNetTable("cs_settings", "p_0", disabledSettings);
assert.equal(cameraState.distance, 1134, "Disabling camera module must restore 1134 default");
assert.equal(cameraState.yaw, 0);
assert.equal(cameraState.target, -1);

assert.equal(warnings.length, 0, `Unexpected runtime warnings: ${warnings.join("; ")}`);
console.log("PANORAMA RUNTIME TESTS PASSED (9/9 assertions, 0 warnings)");
