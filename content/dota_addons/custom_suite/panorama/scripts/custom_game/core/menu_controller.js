// content/dota_addons/custom_suite/panorama/scripts/custom_game/core/menu_controller.js
// Unified Panorama settings window controller: sidebar navigation, module panes,
// JSON profile import/export, compatibility pill, and toast notifications.

"use strict";

(function () {
	const CustomSuite = GameUI.CustomUIConfig().CustomSuite;
	if (!CustomSuite || !CustomSuite.Hotkeys || !CustomSuite.MenuControls) {
		$.Warning("[CustomSuite][MenuController] core dependencies must load first.");
		return;
	}

	const root = $.GetContextPanel();
	const menuWindow = root.FindChildTraverse("CsMenuWindow");
	const toggleBtn = root.FindChildTraverse("CsMenuToggleBtn");
	const toggleLabel = root.FindChildTraverse("CsMenuToggleLabel");
	const closeBtn = root.FindChildTraverse("CsCloseBtn");
	const navList = root.FindChildTraverse("CsNavList");
	const profilesTabBtn = root.FindChildTraverse("CsProfilesTabBtn");
	const moduleView = root.FindChildTraverse("CsModuleView");
	const profilePanel = root.FindChildTraverse("CsProfilePanel");
	const moduleTitle = root.FindChildTraverse("CsModuleTitle");
	const moduleVersion = root.FindChildTraverse("CsModuleVersion");
	const moduleDesc = root.FindChildTraverse("CsModuleDesc");
	const resetModuleBtn = root.FindChildTraverse("CsResetModuleBtn");
	const controlsList = root.FindChildTraverse("CsControlsList");
	const compatPill = root.FindChildTraverse("CsCompatPill");
	const footerStats = root.FindChildTraverse("CsFooterStats");
	const persistenceModeLabel = root.FindChildTraverse("CsPersistenceModeLabel");
	const profileTextEntry = root.FindChildTraverse("CsProfileTextEntry");
	const exportBtn = root.FindChildTraverse("CsExportBtn");
	const importBtn = root.FindChildTraverse("CsImportBtn");
	const cloudSaveBtn = root.FindChildTraverse("CsCloudSaveBtn");
	const resetAllBtn = root.FindChildTraverse("CsResetAllBtn");
	const toastContainer = root.FindChildTraverse("CsToastContainer");

	let isOpen = false;
	let activeTabId = "core";
	let renderedTabId = null;
	let renderedControls = {};

	function showToast(kind, message) {
		if (!toastContainer || !toastContainer.IsValid()) {
			return;
		}
		const toast = $.CreatePanel("Panel", toastContainer, "");
		toast.AddClass("CsToast");
		if (kind === "success") {
			toast.AddClass("CsToastSuccess");
		} else if (kind === "warn") {
			toast.AddClass("CsToastWarn");
		} else if (kind === "error") {
			toast.AddClass("CsToastError");
		}

		const label = $.CreatePanel("Label", toast, "");
		label.AddClass("CsToastText");
		label.text = String(message || "");

		$.Schedule(3.2, () => {
			if (toast && toast.IsValid()) {
				toast.DeleteAsync(0.0);
			}
		});
	}

	function updateLauncherAndHeader() {
		const core = CustomSuite.Store.GetModuleSettings("core") || {};
		const showBtn = core.show_toggle_button !== false;
		if (toggleBtn) {
			toggleBtn.SetHasClass("CsHidden", !showBtn);
		}
		const toggleKey = core.menu_toggle_key || "F6";
		if (toggleLabel) {
			toggleLabel.text = toggleKey === "NONE" ? "SUITE" : ("SUITE [" + toggleKey + "]");
		}

		const manifest = CustomSuite.Store.manifest;
		if (compatPill && manifest) {
			compatPill.RemoveClass("CsCompatOk");
			compatPill.RemoveClass("CsCompatWarn");
			compatPill.RemoveClass("CsCompatErr");
			if (!manifest.compatOk || manifest.compatErrors.length > 0) {
				compatPill.AddClass("CsCompatErr");
				compatPill.text = "COMPAT ERR (" + manifest.compatErrors.length + ")";
			} else if (manifest.compatWarnings.length > 0) {
				compatPill.AddClass("CsCompatWarn");
				compatPill.text = "COMPAT WARN (" + manifest.compatWarnings.length + ")";
			} else {
				compatPill.AddClass("CsCompatOk");
				compatPill.text = "COMPAT OK";
			}
		}

		if (footerStats && manifest) {
			const modCount = Math.max(0, manifest.modules.length - 1);
			const hkCount = CustomSuite.Hotkeys.GetActiveCount();
			footerStats.text = "Модулей: " + modCount + " | Активных горячих клавиш: " + hkCount;
		}

		if (persistenceModeLabel) {
			const meta = CustomSuite.Store.settingsMeta;
			const modes = ["Сессия (NetTables)"];
			if (meta.localConvarActive) {
				modes.push("Локальный архив (FCVAR_ARCHIVE)");
			}
			if (meta.cloudConfigured) {
				modes.push("Облако (HTTP)");
			}
			modes.push("JSON-профиль");
			persistenceModeLabel.text = "Активные каналы хранения: " + modes.join(" + ");
		}
	}

	function renderSidebar() {
		if (!navList || !navList.IsValid()) {
			return;
		}
		navList.RemoveAndDeleteChildren();
		const modules = CustomSuite.Store.manifest.modules || [];

		for (let i = 0; i < modules.length; i++) {
			const schema = modules[i];
			const tab = $.CreatePanel("Panel", navList, "CsTab_" + schema.id);
			tab.AddClass("CsSnippetHost");
			tab.BLoadLayoutSnippet("SnippetNavTab");

			const btn = tab.GetChild(0);
			if (!btn) {
				continue;
			}
			btn.SetHasClass("CsNavTabActive", activeTabId === schema.id);

			const titleLbl = btn.FindChildTraverse("TabTitle");
			const metaLbl = btn.FindChildTraverse("TabMeta");
			const dot = btn.FindChildTraverse("TabStateDot");

			if (titleLbl) titleLbl.text = schema.name;
			if (metaLbl) metaLbl.text = schema.category.toUpperCase() + " · v" + schema.version;
			if (dot) {
				const modSettings = CustomSuite.Store.GetModuleSettings(schema.id);
				const hasEnabled = modSettings && modSettings.enabled !== undefined;
				if (!hasEnabled) {
					dot.AddClass("CsHidden");
				} else {
					dot.SetHasClass("CsDotEnabled", Boolean(modSettings.enabled));
				}
			}

			btn.SetPanelEvent("onactivate", () => {
				CustomSuite.PlaySound("ui_generic_button_click");
				selectTab(schema.id);
			});
		}

		if (profilesTabBtn) {
			profilesTabBtn.SetHasClass("CsNavTabActive", activeTabId === "__profiles__");
		}
	}

	function syncRenderedControlsInPlace() {
		if (!renderedTabId || renderedTabId === "__profiles__") {
			return;
		}
		const modSettings = CustomSuite.Store.GetModuleSettings(renderedTabId);
		if (!modSettings) {
			return;
		}
		const keys = Object.keys(renderedControls);
		for (let i = 0; i < keys.length; i++) {
			const k = keys[i];
			if (modSettings[k] !== undefined && renderedControls[k]) {
				renderedControls[k].syncValue(modSettings[k]);
			}
		}
	}

	function renderActivePane(forceRebuild) {
		if (activeTabId === "__profiles__") {
			CustomSuite.MenuControls.CancelAllTimers();
			renderedTabId = "__profiles__";
			renderedControls = {};
			if (moduleView) moduleView.AddClass("CsHidden");
			if (profilePanel) profilePanel.RemoveClass("CsHidden");
			updateLauncherAndHeader();
			return;
		}

		if (profilePanel) profilePanel.AddClass("CsHidden");
		if (moduleView) moduleView.RemoveClass("CsHidden");

		if (!forceRebuild && renderedTabId === activeTabId) {
			syncRenderedControlsInPlace();
			return;
		}

		CustomSuite.MenuControls.CancelAllTimers();
		renderedTabId = activeTabId;
		renderedControls = {};

		const schema = CustomSuite.Store.GetSchema(activeTabId);
		if (!schema) {
			return;
		}

		if (moduleTitle) moduleTitle.text = schema.name;
		if (moduleVersion) moduleVersion.text = "v" + schema.version;
		if (moduleDesc) moduleDesc.text = schema.description;

		if (!controlsList || !controlsList.IsValid()) {
			return;
		}
		controlsList.RemoveAndDeleteChildren();

		const modSettings = CustomSuite.Store.GetModuleSettings(schema.id) || {};
		for (let i = 0; i < schema.fields.length; i++) {
			const field = schema.fields[i];
			const val = modSettings[field.key] !== undefined ? modSettings[field.key] : field.default;
			const handle = CustomSuite.MenuControls.Create(controlsList, schema.id, field, val);
			if (handle) {
				renderedControls[field.key] = handle;
			}
		}
	}

	function selectTab(tabId) {
		activeTabId = tabId;
		renderSidebar();
		renderActivePane(true);
	}

	function setOpen(nextOpen) {
		isOpen = Boolean(nextOpen);
		if (menuWindow) {
			menuWindow.SetHasClass("CsHidden", !isOpen);
		}
		if (isOpen) {
			renderSidebar();
			renderActivePane(true);
			updateLauncherAndHeader();
		} else {
			CustomSuite.MenuControls.CancelAllTimers();
		}
		CustomSuite.EventBus.Emit("menu:visibility_changed", { isOpen });
	}

	function bindButton(btn, fn) {
		if (btn) {
			btn.SetPanelEvent("onactivate", () => {
				CustomSuite.PlaySound("ui_generic_button_click");
				fn();
			});
		}
	}

	bindButton(toggleBtn, () => setOpen(!isOpen));
	bindButton(closeBtn, () => setOpen(false));
	bindButton(profilesTabBtn, () => selectTab("__profiles__"));
	bindButton(resetModuleBtn, () => {
		if (activeTabId !== "__profiles__") {
			CustomSuite.RPC.ResetModule(activeTabId);
		}
	});
	bindButton(exportBtn, () => CustomSuite.RPC.ExportConfig());
	bindButton(importBtn, () => {
		if (profileTextEntry) {
			CustomSuite.RPC.ImportConfig(profileTextEntry.text);
		}
	});
	bindButton(cloudSaveBtn, () => CustomSuite.RPC.CloudSave());
	bindButton(resetAllBtn, () => CustomSuite.RPC.ResetAll());

	CustomSuite.Hotkeys.RegisterAction("core.menu_toggle_key", {
		description: "Toggle CustomSuite Menu",
		onPress() {
			CustomSuite.PlaySound("ui_generic_button_click");
			setOpen(!isOpen);
		},
	});

	CustomSuite.EventBus.On("manifest:updated", "menu_controller", () => {
		if (activeTabId !== "__profiles__" && !CustomSuite.Store.GetSchema(activeTabId)) {
			activeTabId = "core";
		}
		updateLauncherAndHeader();
		if (isOpen) {
			renderSidebar();
			renderActivePane(true);
		}
	});

	CustomSuite.EventBus.On("settings:updated", "menu_controller", () => {
		updateLauncherAndHeader();
		if (isOpen) {
			renderSidebar();
			renderActivePane(false);
		}
	});

	CustomSuite.EventBus.On("settings:local_preview", "menu_controller", (ev) => {
		if (isOpen && ev && ev.moduleId === renderedTabId) {
			syncRenderedControlsInPlace();
		}
	});

	CustomSuite.EventBus.On("hotkeys:synced", "menu_controller", () => updateLauncherAndHeader());
	CustomSuite.EventBus.On("ui:toast", "menu_controller", (data) => showToast(data.kind || "info", data.message || ""));
	CustomSuite.EventBus.On("ui:config_exported", "menu_controller", (data) => {
		if (profileTextEntry && data && typeof data.payload === "string") {
			profileTextEntry.text = data.payload;
			profileTextEntry.SelectAll();
		}
	});

	CustomSuite.Menu = {
		IsOpen() { return isOpen; },
		Open() { setOpen(true); },
		Close() { setOpen(false); },
		Toggle() { setOpen(!isOpen); },
		SelectTab: selectTab,
		ShowToast: showToast,
	};
})();
