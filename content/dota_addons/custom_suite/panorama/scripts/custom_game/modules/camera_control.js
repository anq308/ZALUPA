// content/dota_addons/custom_suite/panorama/scripts/custom_game/modules/camera_control.js
// Module #1: Camera Control (Client Panorama Runtime)
// Uses verified GameUI camera APIs, shared MouseCallback multiplexer, smooth
// exponential distance interpolation, hero follow lock, respawn centering, and hotkeys.

"use strict";

(function () {
	const CustomSuite = GameUI.CustomUIConfig().CustomSuite;
	if (!CustomSuite) {
		$.Warning("[CustomSuite][CameraControl] client_core.js must be loaded first.");
		return;
	}

	const MODULE_ID = "camera_control";
	const DOTA_DEFAULT_DISTANCE = 1134;
	const DOTA_DEFAULT_PITCH_MIN = 35;
	const DOTA_DEFAULT_PITCH_MAX = 60;
	const DOTA_DEFAULT_YAW = 0;
	const DOTA_DEFAULT_HEIGHT = 0;
	const MIN_DISTANCE = 900;
	const MAX_DISTANCE = 3000;
	const TICK_INTERVAL = 0.016;

	let settings = {
		enabled: true,
		distance: 1450,
		smooth_zoom: true,
		smooth_speed: 12,
		wheel_zoom_mode: "ctrl",
		wheel_step: 75,
		pitch_min: DOTA_DEFAULT_PITCH_MIN,
		pitch_max: DOTA_DEFAULT_PITCH_MAX,
		yaw: DOTA_DEFAULT_YAW,
		height_offset: DOTA_DEFAULT_HEIGHT,
		terrain_adjustment: true,
		hero_lock: false,
		center_on_respawn: true,
	};

	let currentDistance = DOTA_DEFAULT_DISTANCE;
	let targetDistance = 1450;
	let lastFrameTime = 0;
	let tickScheduleId = null;
	let wheelSaveTimerId = null;
	let lastLockAppliedEntity = -1;
	let hasInitializedDistance = false;

	function updateStatusBadge() {
		if (!settings.enabled) {
			CustomSuite.StatusHud.ClearBadge(MODULE_ID);
			return;
		}
		const distText = String(Math.round(currentDistance));
		const lockText = settings.hero_lock ? " | LOCK" : "";
		const yawText = settings.yaw !== 0 ? (" | YAW " + Math.round(settings.yaw) + "°") : "";
		CustomSuite.StatusHud.SetBadge(MODULE_ID, "CAM " + distText + lockText + yawText);
	}

	function applyStaticCameraParameters() {
		if (!settings.enabled) {
			return;
		}
		const pMin = CustomSuite.Net.clamp(Number(settings.pitch_min) || DOTA_DEFAULT_PITCH_MIN, 20, 85);
		const pMax = CustomSuite.Net.clamp(
			Math.max(pMin, Number(settings.pitch_max) || DOTA_DEFAULT_PITCH_MAX),
			25,
			89
		);
		const yaw = CustomSuite.Net.clamp(Number(settings.yaw) || 0, -180, 180);
		const heightOffset = CustomSuite.Net.clamp(Number(settings.height_offset) || 0, -200, 400);

		GameUI.SetCameraPitchMin(pMin);
		GameUI.SetCameraPitchMax(pMax);
		GameUI.SetCameraYaw(yaw);
		GameUI.SetCameraLookAtPositionHeightOffset(heightOffset);
		GameUI.SetCameraTerrainAdjustmentEnabled(Boolean(settings.terrain_adjustment));
	}

	function applyHeroLock() {
		if (!settings.enabled || !settings.hero_lock) {
			if (lastLockAppliedEntity !== -1) {
				GameUI.SetCameraTarget(-1);
				lastLockAppliedEntity = -1;
			}
			return;
		}

		const localId = Players.GetLocalPlayer();
		if (!Players.IsValidPlayerID(localId)) {
			return;
		}
		const heroIndex = Players.GetPlayerHeroEntityIndex(localId);
		if (heroIndex > 0 && Entities.IsAlive(heroIndex)) {
			if (lastLockAppliedEntity !== heroIndex) {
				GameUI.SetCameraTarget(heroIndex);
				lastLockAppliedEntity = heroIndex;
			}
		} else if (lastLockAppliedEntity !== -1) {
			GameUI.SetCameraTarget(-1);
			lastLockAppliedEntity = -1;
		}
	}

	function restoreDotaDefaultsLocally() {
		GameUI.SetCameraDistance(DOTA_DEFAULT_DISTANCE);
		GameUI.SetCameraPitchMin(DOTA_DEFAULT_PITCH_MIN);
		GameUI.SetCameraPitchMax(DOTA_DEFAULT_PITCH_MAX);
		GameUI.SetCameraYaw(DOTA_DEFAULT_YAW);
		GameUI.SetCameraLookAtPositionHeightOffset(DOTA_DEFAULT_HEIGHT);
		GameUI.SetCameraTerrainAdjustmentEnabled(true);
		GameUI.SetCameraTarget(-1);
		lastLockAppliedEntity = -1;
		currentDistance = DOTA_DEFAULT_DISTANCE;
		CustomSuite.StatusHud.ClearBadge(MODULE_ID);
	}

	function stopTickLoop() {
		if (tickScheduleId !== null) {
			$.CancelScheduled(tickScheduleId);
			tickScheduleId = null;
		}
	}

	function runTick() {
		tickScheduleId = null;
		if (!settings.enabled) {
			return;
		}

		const now = Game.Time();
		const dt = lastFrameTime > 0 ? CustomSuite.Net.clamp(now - lastFrameTime, 0.001, 0.1) : TICK_INTERVAL;
		lastFrameTime = now;

		if (settings.smooth_zoom) {
			const speed = CustomSuite.Net.clamp(Number(settings.smooth_speed) || 12, 2, 25);
			const alpha = 1.0 - Math.exp(-speed * dt);
			const diff = targetDistance - currentDistance;
			if (Math.abs(diff) < 0.5) {
				currentDistance = targetDistance;
			} else {
				currentDistance = currentDistance + diff * alpha;
			}
		} else {
			currentDistance = targetDistance;
		}

		GameUI.SetCameraDistance(currentDistance);
		applyHeroLock();
		updateStatusBadge();

		tickScheduleId = $.Schedule(TICK_INTERVAL, runTick);
	}

	function ensureTickLoop() {
		if (tickScheduleId === null && settings.enabled) {
			lastFrameTime = Game.Time();
			tickScheduleId = $.Schedule(TICK_INTERVAL, runTick);
		}
	}

	function adjustDistanceByDelta(delta) {
		if (!settings.enabled) {
			return;
		}
		const nextDist = CustomSuite.Net.clamp(targetDistance + delta, MIN_DISTANCE, MAX_DISTANCE);
		if (nextDist === targetDistance) {
			return;
		}
		targetDistance = nextDist;
		settings.distance = nextDist;
		CustomSuite.Store.ApplyLocalPreview(MODULE_ID, "distance", nextDist);

		if (wheelSaveTimerId !== null) {
			$.CancelScheduled(wheelSaveTimerId);
		}
		wheelSaveTimerId = $.Schedule(0.15, () => {
			wheelSaveTimerId = null;
			CustomSuite.RPC.SetSetting(MODULE_ID, "distance", targetDistance, false);
		});
	}

	function isWheelModifierActive() {
		const mode = settings.wheel_zoom_mode;
		if (mode === "off") {
			return false;
		}
		if (mode === "always") {
			return true;
		}
		if (mode === "ctrl") {
			return GameUI.IsControlDown();
		}
		if (mode === "alt") {
			return GameUI.IsAltDown();
		}
		if (mode === "shift") {
			return GameUI.IsShiftDown();
		}
		return false;
	}

	function onMouseEvent(eventName, value) {
		if (!settings.enabled) {
			return false;
		}
		// Never hijack mouse wheel while the settings window is open.
		if (CustomSuite.Menu && CustomSuite.Menu.IsOpen()) {
			return false;
		}
		if (eventName !== "wheeled") {
			return false;
		}
		if (!isWheelModifierActive()) {
			return false;
		}

		const step = CustomSuite.Net.clamp(Number(settings.wheel_step) || 75, 25, 250);
		// MouseScrollDirection: 1 = wheel up (zoom in), -1 = wheel down (zoom out).
		const delta = value > 0 ? -step : step;
		adjustDistanceByDelta(delta);
		return true;
	}

	function registerHotkeys() {
		if (!CustomSuite.Hotkeys) {
			return;
		}
		CustomSuite.Hotkeys.RegisterAction(MODULE_ID + ".key_zoom_in", {
			description: "Camera Zoom In",
			onPress() {
				const step = CustomSuite.Net.clamp(Number(settings.wheel_step) || 75, 25, 250);
				adjustDistanceByDelta(-step);
			},
		});

		CustomSuite.Hotkeys.RegisterAction(MODULE_ID + ".key_zoom_out", {
			description: "Camera Zoom Out",
			onPress() {
				const step = CustomSuite.Net.clamp(Number(settings.wheel_step) || 75, 25, 250);
				adjustDistanceByDelta(step);
			},
		});

		CustomSuite.Hotkeys.RegisterAction(MODULE_ID + ".key_reset", {
			description: "Camera Reset to Dota Default",
			onPress() {
				if (!settings.enabled) {
					return;
				}
				targetDistance = DOTA_DEFAULT_DISTANCE;
				CustomSuite.PlaySound("ui_generic_button_click");
				CustomSuite.RPC.SendModuleAction(MODULE_ID, "apply_dota_defaults", {});
			},
		});

		CustomSuite.Hotkeys.RegisterAction(MODULE_ID + ".key_toggle_lock", {
			description: "Toggle Camera Hero Lock",
			onPress() {
				if (!settings.enabled) {
					return;
				}
				const nextLock = !settings.hero_lock;
				settings.hero_lock = nextLock;
				CustomSuite.PlaySound("ui_generic_button_click");
				CustomSuite.Store.ApplyLocalPreview(MODULE_ID, "hero_lock", nextLock);
				CustomSuite.RPC.SetSetting(MODULE_ID, "hero_lock", nextLock, false);
				applyHeroLock();
				updateStatusBadge();
			},
		});
	}

	CustomSuite.Modules.Register({
		id: MODULE_ID,

		onInit() {
			CustomSuite.Input.RegisterMouseHandler(MODULE_ID, 20, onMouseEvent);
			registerHotkeys();
		},

		onSettingsChanged(nextSettings) {
			const wasEnabled = settings.enabled;
			settings = Object.assign({}, settings, nextSettings);
			targetDistance = CustomSuite.Net.clamp(Number(settings.distance) || DOTA_DEFAULT_DISTANCE, MIN_DISTANCE, MAX_DISTANCE);

			if (!hasInitializedDistance) {
				currentDistance = targetDistance;
				hasInitializedDistance = true;
			}

			if (!settings.enabled) {
				stopTickLoop();
				if (wasEnabled) {
					restoreDotaDefaultsLocally();
				}
				return;
			}

			applyStaticCameraParameters();
			applyHeroLock();
			if (!settings.smooth_zoom) {
				currentDistance = targetDistance;
				GameUI.SetCameraDistance(currentDistance);
			}
			updateStatusBadge();
			ensureTickLoop();
		},

		onHeroSpawned(eventData) {
			if (!settings.enabled || !settings.center_on_respawn) {
				return;
			}
			const heroIndex = Number(eventData && eventData.heroIndex) || Players.GetPlayerHeroEntityIndex(Players.GetLocalPlayer());
			if (heroIndex > 0) {
				GameUI.MoveCameraToEntity(heroIndex);
			}
		},

		onShutdown() {
			stopTickLoop();
			if (wheelSaveTimerId !== null) {
				$.CancelScheduled(wheelSaveTimerId);
				wheelSaveTimerId = null;
			}
			CustomSuite.Input.UnregisterMouseHandler(MODULE_ID);
			if (CustomSuite.Hotkeys) {
				CustomSuite.Hotkeys.UnregisterAction(MODULE_ID + ".key_zoom_in");
				CustomSuite.Hotkeys.UnregisterAction(MODULE_ID + ".key_zoom_out");
				CustomSuite.Hotkeys.UnregisterAction(MODULE_ID + ".key_reset");
				CustomSuite.Hotkeys.UnregisterAction(MODULE_ID + ".key_toggle_lock");
			}
			restoreDotaDefaultsLocally();
		},
	});
})();
