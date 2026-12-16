// content/dota_addons/custom_suite/panorama/scripts/custom_game/core/client_core.js
// Client core: reactive CustomNetTables Store, client module registry,
// Server RPC bridge, and engine event subscriptions.

"use strict";

(function () {
	const CustomSuite = GameUI.CustomUIConfig().CustomSuite;
	if (!CustomSuite || !CustomSuite.EventBus) {
		$.Warning("[CustomSuite][ClientCore] client_infra.js must be loaded first.");
		return;
	}

	const { toArray, toBool, clamp } = CustomSuite.Net;
	const { EventBus, Input, StatusHud } = CustomSuite;

	const NETTABLE_MODULES = "cs_modules";
	const NETTABLE_SETTINGS = "cs_settings";

	const Store = {
		manifest: {
			version: 1,
			compatOk: true,
			compatWarnings: [],
			compatErrors: [],
			modules: [],
		},
		schemasById: {},
		settingsMeta: {
			revision: 0,
			cloudConfigured: false,
			localConvarActive: false,
		},
		settings: {},

		GetLocalPlayerKey() {
			return "p_" + String(Game.GetLocalPlayerID());
		},

		GetSchema(moduleId) {
			return this.schemasById[moduleId] || null;
		},

		GetModuleSettings(moduleId) {
			return this.settings[moduleId] || null;
		},

		GetValue(moduleId, key, fallback) {
			const mod = this.settings[moduleId];
			if (!mod || mod[key] === undefined) {
				return fallback;
			}
			return mod[key];
		},

		ApplyManifest(rawManifest) {
			if (!rawManifest || typeof rawManifest !== "object") {
				return;
			}
			const rawModules = toArray(rawManifest.modules);
			const normalizedModules = [];
			const nextSchemas = {};

			for (let i = 0; i < rawModules.length; i++) {
				const m = rawModules[i];
				if (!m || !m.id) {
					continue;
				}
				const fields = toArray(m.fields).map((f) => {
					const copy = {
						key: String(f.key),
						type: String(f.type),
						label: String(f.label || f.key),
						description: String(f.description || ""),
						default: f.default,
						min: typeof f.min === "number" ? f.min : undefined,
						max: typeof f.max === "number" ? f.max : undefined,
						step: typeof f.step === "number" ? f.step : undefined,
						unit: f.unit ? String(f.unit) : "",
						options: f.options ? toArray(f.options).map((o) => ({
							id: String(o.id),
							label: String(o.label || o.id),
						})) : undefined,
					};
					if (copy.type === "bool") {
						copy.default = toBool(copy.default, false);
					}
					return copy;
				});

				const schema = {
					id: String(m.id),
					name: String(m.name || m.id),
					category: String(m.category || "utility"),
					order: Number(m.order) || 0,
					version: String(m.version || "1.0.0"),
					description: String(m.description || ""),
					dependencies: toArray(m.dependencies),
					conflicts: toArray(m.conflicts),
					capabilities: toArray(m.capabilities),
					fields,
				};
				normalizedModules.push(schema);
				nextSchemas[schema.id] = schema;
			}

			this.manifest = {
				version: Number(rawManifest.version) || 1,
				compatOk: toBool(rawManifest.compatOk, true),
				compatWarnings: toArray(rawManifest.compatWarnings),
				compatErrors: toArray(rawManifest.compatErrors),
				modules: normalizedModules,
			};
			this.schemasById = nextSchemas;

			EventBus.Emit("manifest:updated", this.manifest);

			const cachedSettings = CustomNetTables.GetTableValue(NETTABLE_SETTINGS, this.GetLocalPlayerKey());
			if (cachedSettings) {
				this.ApplySettings(cachedSettings);
			}
		},

		ApplySettings(rawPayload) {
			if (!rawPayload || typeof rawPayload !== "object") {
				return;
			}
			const rawModules = rawPayload.modules || {};
			const normalized = {};

			const schemaIds = Object.keys(this.schemasById);
			for (let i = 0; i < schemaIds.length; i++) {
				const modId = schemaIds[i];
				const schema = this.schemasById[modId];
				const incoming = rawModules[modId] || {};
				const modOut = {};

				for (let j = 0; j < schema.fields.length; j++) {
					const field = schema.fields[j];
					const val = incoming[field.key];
					if (field.type === "bool") {
						modOut[field.key] = val !== undefined ? toBool(val, field.default) : toBool(field.default, false);
					} else if (field.type === "number") {
						const num = val !== undefined ? Number(val) : Number(field.default);
						const min = field.min !== undefined ? field.min : -1e9;
						const max = field.max !== undefined ? field.max : 1e9;
						modOut[field.key] = clamp(isFinite(num) ? num : Number(field.default) || 0, min, max);
					} else {
						modOut[field.key] = val !== undefined ? String(val) : String(field.default || "");
					}
				}
				normalized[modId] = modOut;
			}

			this.settingsMeta = {
				revision: Number(rawPayload.revision) || 0,
				cloudConfigured: toBool(rawPayload.cloudConfigured, false),
				localConvarActive: toBool(rawPayload.localConvarActive, false),
			};
			this.settings = normalized;

			StatusHud.Render();
			EventBus.Emit("settings:updated", {
				meta: this.settingsMeta,
				settings: this.settings,
			});
			Modules.NotifySettingsUpdated(this.settings);
		},

		ApplyLocalPreview(moduleId, key, value) {
			if (!this.settings[moduleId]) {
				this.settings[moduleId] = {};
			}
			this.settings[moduleId][key] = value;
			EventBus.Emit("settings:local_preview", {
				moduleId,
				key,
				value,
				moduleSettings: this.settings[moduleId],
			});
			Modules.NotifySettingsUpdated(this.settings, moduleId);
		},
	};

	const clientModules = {};
	const initializedClientModules = {};

	const Modules = {
		Register(moduleDef) {
			if (!moduleDef || typeof moduleDef.id !== "string" || !moduleDef.id) {
				$.Warning("[CustomSuite][ClientModules] Invalid client module definition.");
				return false;
			}
			if (clientModules[moduleDef.id]) {
				$.Warning("[CustomSuite][ClientModules] Duplicate client module: " + moduleDef.id);
				return false;
			}
			clientModules[moduleDef.id] = moduleDef;
			this._TryInitModule(moduleDef);
			return true;
		},

		Get(moduleId) {
			return clientModules[moduleId] || null;
		},

		_TryInitModule(moduleDef) {
			if (initializedClientModules[moduleDef.id]) {
				return;
			}
			if (typeof moduleDef.onInit === "function") {
				try {
					moduleDef.onInit(CustomSuite);
				} catch (err) {
					$.Warning("[CustomSuite][ClientModules:onInit:" + moduleDef.id + "] " + err);
					return;
				}
			}
			initializedClientModules[moduleDef.id] = true;

			const existing = Store.GetModuleSettings(moduleDef.id);
			if (existing && typeof moduleDef.onSettingsChanged === "function") {
				try {
					moduleDef.onSettingsChanged(existing);
				} catch (err) {
					$.Warning("[CustomSuite][ClientModules:onSettingsChanged:" + moduleDef.id + "] " + err);
				}
			}
		},

		NotifySettingsUpdated(allSettings, onlyModuleId) {
			const ids = onlyModuleId ? [onlyModuleId] : Object.keys(clientModules);
			for (let i = 0; i < ids.length; i++) {
				const id = ids[i];
				const mod = clientModules[id];
				if (mod && initializedClientModules[id] && allSettings[id] && typeof mod.onSettingsChanged === "function") {
					try {
						mod.onSettingsChanged(allSettings[id]);
					} catch (err) {
						$.Warning("[CustomSuite][ClientModules:onSettingsChanged:" + id + "] " + err);
					}
				}
			}
		},

		NotifyHeroSpawned(eventData) {
			const ids = Object.keys(clientModules);
			for (let i = 0; i < ids.length; i++) {
				const mod = clientModules[ids[i]];
				if (mod && initializedClientModules[mod.id] && typeof mod.onHeroSpawned === "function") {
					try {
						mod.onHeroSpawned(eventData);
					} catch (err) {
						$.Warning("[CustomSuite][ClientModules:onHeroSpawned:" + mod.id + "] " + err);
					}
				}
			}
		},

		ShutdownAll() {
			const ids = Object.keys(clientModules);
			for (let i = 0; i < ids.length; i++) {
				const mod = clientModules[ids[i]];
				if (mod && initializedClientModules[mod.id] && typeof mod.onShutdown === "function") {
					try {
						mod.onShutdown();
					} catch (err) {
						$.Warning("[CustomSuite][ClientModules:onShutdown:" + mod.id + "] " + err);
					}
				}
				Input.UnregisterMouseHandler(ids[i]);
				EventBus.OffOwner(ids[i]);
				StatusHud.ClearBadge(ids[i]);
			}
		},
	};

	const RPC = {
		RequestSync() {
			GameEvents.SendCustomGameEventToServer("cs_request_sync", {});
		},
		SetSetting(moduleId, key, value, forceRebind) {
			GameEvents.SendCustomGameEventToServer("cs_set_setting", {
				moduleId: String(moduleId),
				key: String(key),
				value: typeof value === "boolean" ? (value ? 1 : 0) : value,
				forceRebind: forceRebind ? 1 : 0,
			});
		},
		ResetModule(moduleId) {
			GameEvents.SendCustomGameEventToServer("cs_reset_module", {
				moduleId: String(moduleId),
			});
		},
		ResetAll() {
			GameEvents.SendCustomGameEventToServer("cs_reset_all", {});
		},
		ExportConfig() {
			GameEvents.SendCustomGameEventToServer("cs_export_config", {});
		},
		ImportConfig(payload) {
			GameEvents.SendCustomGameEventToServer("cs_import_config", {
				payload: String(payload || ""),
			});
		},
		CloudSave() {
			GameEvents.SendCustomGameEventToServer("cs_cloud_save", {});
		},
		SendModuleAction(moduleId, action, payload) {
			GameEvents.SendCustomGameEventToServer("cs_module_action", {
				moduleId: String(moduleId),
				action: String(action),
				payload: payload || {},
			});
		},
	};

	const netTableListeners = [];
	const gameEventListeners = [];

	function subscribeEngineEvents() {
		netTableListeners.push(
			CustomNetTables.SubscribeNetTableListener(NETTABLE_MODULES, (tableName, key, data) => {
				if (key === "manifest" && data) {
					Store.ApplyManifest(data);
				}
			})
		);

		netTableListeners.push(
			CustomNetTables.SubscribeNetTableListener(NETTABLE_SETTINGS, (tableName, key, data) => {
				if (key === Store.GetLocalPlayerKey() && data) {
					Store.ApplySettings(data);
				}
			})
		);

		gameEventListeners.push(
			GameEvents.Subscribe("cs_toast", (data) => {
				EventBus.Emit("ui:toast", data || {});
			})
		);

		gameEventListeners.push(
			GameEvents.Subscribe("cs_config_exported", (data) => {
				EventBus.Emit("ui:config_exported", data || {});
			})
		);

		gameEventListeners.push(
			GameEvents.Subscribe("cs_hero_spawned", (data) => {
				EventBus.Emit("game:hero_spawned", data || {});
				Modules.NotifyHeroSpawned(data || {});
			})
		);
	}

	function hydrateInitialState() {
		const manifest = CustomNetTables.GetTableValue(NETTABLE_MODULES, "manifest");
		if (manifest) {
			Store.ApplyManifest(manifest);
		}
		const settings = CustomNetTables.GetTableValue(NETTABLE_SETTINGS, Store.GetLocalPlayerKey());
		if (settings) {
			Store.ApplySettings(settings);
		}
		RPC.RequestSync();
	}

	CustomSuite.Store = Store;
	CustomSuite.Modules = Modules;
	CustomSuite.RPC = RPC;
	CustomSuite.PlaySound = function (soundName) {
		if (Store.GetValue("core", "play_ui_sounds", true) && soundName) {
			Game.EmitSound(soundName);
		}
	};
	CustomSuite.Destroy = function () {
		Modules.ShutdownAll();
		for (let i = 0; i < netTableListeners.length; i++) {
			CustomNetTables.UnsubscribeNetTableListener(netTableListeners[i]);
		}
		for (let i = 0; i < gameEventListeners.length; i++) {
			GameEvents.Unsubscribe(gameEventListeners[i]);
		}
		netTableListeners.length = 0;
		gameEventListeners.length = 0;
	};

	subscribeEngineEvents();
	$.Schedule(0.05, hydrateInitialState);
})();
