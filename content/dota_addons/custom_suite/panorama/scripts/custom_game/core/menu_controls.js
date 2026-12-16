// content/dota_addons/custom_suite/panorama/scripts/custom_game/core/menu_controls.js
// Schema-driven Panorama UI control builders (bool toggle, number slider with
// debounced save & in-place sync, select dropdown, hotkey selector).

"use strict";

(function () {
	const CustomSuite = GameUI.CustomUIConfig().CustomSuite;
	if (!CustomSuite || !CustomSuite.Hotkeys) {
		$.Warning("[CustomSuite][MenuControls] client_core.js and hotkey_manager.js must load first.");
		return;
	}

	const sliderDebounceTimers = {};

	function formatNumberValue(val, step, unit) {
		const num = Number(val);
		if (!isFinite(num)) {
			return "0" + (unit || "");
		}
		let decimals = 0;
		if (typeof step === "number" && step > 0 && step < 1) {
			const str = String(step);
			const dot = str.indexOf(".");
			if (dot >= 0) {
				decimals = str.length - dot - 1;
			}
		}
		return num.toFixed(decimals) + (unit || "");
	}

	function snapToStep(val, min, max, step) {
		let clamped = CustomSuite.Net.clamp(val, min, max);
		if (typeof step === "number" && step > 0) {
			const steps = Math.round((clamped - min) / step);
			clamped = CustomSuite.Net.clamp(min + steps * step, min, max);
		}
		return clamped;
	}

	function cancelAllTimers() {
		const keys = Object.keys(sliderDebounceTimers);
		for (let i = 0; i < keys.length; i++) {
			const id = sliderDebounceTimers[keys[i]];
			if (id !== undefined) {
				$.CancelScheduled(id);
			}
			delete sliderDebounceTimers[keys[i]];
		}
	}

	function buildBoolControl(parent, schemaId, field, currentValue) {
		const rowHost = $.CreatePanel("Panel", parent, "CsField_" + schemaId + "_" + field.key);
		rowHost.AddClass("CsSnippetHost");
		rowHost.BLoadLayoutSnippet("SnippetControlToggle");

		const lbl = rowHost.FindChildTraverse("ControlLabel");
		const desc = rowHost.FindChildTraverse("ControlDesc");
		const toggle = rowHost.FindChildTraverse("ControlToggle");

		if (lbl) lbl.text = field.label;
		if (desc) desc.text = field.description;

		if (toggle) {
			toggle.SetSelected(Boolean(currentValue));
			toggle.SetPanelEvent("onactivate", () => {
				const nextVal = toggle.IsSelected();
				CustomSuite.PlaySound("ui_generic_button_click");
				CustomSuite.Store.ApplyLocalPreview(schemaId, field.key, nextVal);
				CustomSuite.RPC.SetSetting(schemaId, field.key, nextVal, false);
			});
		}

		return {
			syncValue(val) {
				if (toggle && toggle.IsValid()) {
					toggle.SetSelected(Boolean(val));
				}
			},
		};
	}

	function buildNumberControl(parent, schemaId, field, currentValue) {
		const rowHost = $.CreatePanel("Panel", parent, "CsField_" + schemaId + "_" + field.key);
		rowHost.AddClass("CsSnippetHost");
		rowHost.BLoadLayoutSnippet("SnippetControlSlider");

		const lbl = rowHost.FindChildTraverse("ControlLabel");
		const desc = rowHost.FindChildTraverse("ControlDesc");
		const valLbl = rowHost.FindChildTraverse("ControlValue");
		const minLbl = rowHost.FindChildTraverse("SliderMinLabel");
		const maxLbl = rowHost.FindChildTraverse("SliderMaxLabel");
		const slider = rowHost.FindChildTraverse("ControlSlider");

		const minVal = typeof field.min === "number" ? field.min : 0;
		const maxVal = typeof field.max === "number" ? field.max : 100;
		const stepVal = typeof field.step === "number" ? field.step : 1;
		const initial = snapToStep(Number(currentValue), minVal, maxVal, stepVal);

		if (lbl) lbl.text = field.label;
		if (desc) desc.text = field.description;
		if (minLbl) minLbl.text = formatNumberValue(minVal, stepVal, "");
		if (maxLbl) maxLbl.text = formatNumberValue(maxVal, stepVal, "");
		if (valLbl) valLbl.text = formatNumberValue(initial, stepVal, field.unit);

		if (slider) {
			slider.min = minVal;
			slider.max = maxVal;
			slider.increment = stepVal;
			slider.SetValueNoEvents(initial);

			const debounceKey = schemaId + "." + field.key;
			slider.SetPanelEvent("onvaluechanged", () => {
				const snapped = snapToStep(slider.value, minVal, maxVal, stepVal);
				if (valLbl) {
					valLbl.text = formatNumberValue(snapped, stepVal, field.unit);
				}
				CustomSuite.Store.ApplyLocalPreview(schemaId, field.key, snapped);

				if (sliderDebounceTimers[debounceKey] !== undefined) {
					$.CancelScheduled(sliderDebounceTimers[debounceKey]);
				}
				sliderDebounceTimers[debounceKey] = $.Schedule(0.08, () => {
					delete sliderDebounceTimers[debounceKey];
					CustomSuite.RPC.SetSetting(schemaId, field.key, snapped, false);
				});
			});
		}

		return {
			syncValue(val) {
				const snapped = snapToStep(Number(val), minVal, maxVal, stepVal);
				if (slider && slider.IsValid() && !slider.mousedown) {
					slider.SetValueNoEvents(snapped);
					if (valLbl && valLbl.IsValid()) {
						valLbl.text = formatNumberValue(snapped, stepVal, field.unit);
					}
				}
			},
		};
	}

	function buildSelectControl(parent, schemaId, field, currentValue) {
		const rowHost = $.CreatePanel("Panel", parent, "CsField_" + schemaId + "_" + field.key);
		rowHost.AddClass("CsSnippetHost");
		rowHost.BLoadLayoutSnippet("SnippetControlSelect");

		const lbl = rowHost.FindChildTraverse("ControlLabel");
		const desc = rowHost.FindChildTraverse("ControlDesc");
		const dd = rowHost.FindChildTraverse("ControlDropDown");

		if (lbl) lbl.text = field.label;
		if (desc) desc.text = field.description;

		let isSyncing = false;
		if (dd && Array.isArray(field.options)) {
			dd.RemoveAllOptions();
			for (let i = 0; i < field.options.length; i++) {
				const opt = field.options[i];
				const optLabel = $.CreatePanel("Label", dd, opt.id);
				optLabel.text = opt.label;
				dd.AddOption(optLabel);
			}
			const targetId = String(currentValue || field.default || "");
			if (dd.HasOption(targetId)) {
				dd.SetSelected(targetId);
			}
			dd.SetPanelEvent("oninputsubmit", () => {
				if (isSyncing) {
					return;
				}
				const selected = dd.GetSelected();
				if (selected && selected.id) {
					CustomSuite.PlaySound("ui_generic_button_click");
					CustomSuite.RPC.SetSetting(schemaId, field.key, selected.id, false);
				}
			});
		}

		return {
			syncValue(val) {
				const nextId = String(val || field.default || "");
				if (dd && dd.IsValid() && dd.HasOption(nextId)) {
					isSyncing = true;
					dd.SetSelected(nextId);
					isSyncing = false;
				}
			},
		};
	}

	function buildHotkeyControl(parent, schemaId, field, currentValue) {
		const rowHost = $.CreatePanel("Panel", parent, "CsField_" + schemaId + "_" + field.key);
		rowHost.AddClass("CsSnippetHost");
		rowHost.BLoadLayoutSnippet("SnippetControlHotkey");

		const lbl = rowHost.FindChildTraverse("ControlLabel");
		const desc = rowHost.FindChildTraverse("ControlDesc");
		const dd = rowHost.FindChildTraverse("ControlHotkey");
		const clearBtn = rowHost.FindChildTraverse("ControlHotkeyClear");

		if (lbl) lbl.text = field.label;
		if (desc) desc.text = field.description;

		let isSyncing = false;
		if (dd) {
			dd.RemoveAllOptions();
			const keys = CustomSuite.Hotkeys.KEY_OPTIONS;
			for (let i = 0; i < keys.length; i++) {
				const k = keys[i];
				const optLabel = $.CreatePanel("Label", dd, k);
				optLabel.text = k === "NONE" ? "Не назначена" : k;
				dd.AddOption(optLabel);
			}
			const bound = String(currentValue || "NONE").toUpperCase();
			if (dd.HasOption(bound)) {
				dd.SetSelected(bound);
			}
			dd.SetPanelEvent("oninputsubmit", () => {
				if (isSyncing) {
					return;
				}
				const selected = dd.GetSelected();
				if (selected && selected.id) {
					CustomSuite.PlaySound("ui_generic_button_click");
					CustomSuite.RPC.SetSetting(schemaId, field.key, selected.id, false);
				}
			});
		}

		if (clearBtn) {
			clearBtn.SetPanelEvent("onactivate", () => {
				CustomSuite.PlaySound("ui_generic_button_click");
				CustomSuite.RPC.SetSetting(schemaId, field.key, "NONE", false);
			});
		}

		return {
			syncValue(val) {
				const nextKey = String(val || "NONE").toUpperCase();
				if (dd && dd.IsValid() && dd.HasOption(nextKey)) {
					isSyncing = true;
					dd.SetSelected(nextKey);
					isSyncing = false;
				}
			},
		};
	}

	CustomSuite.MenuControls = {
		CancelAllTimers: cancelAllTimers,
		Create(parent, schemaId, field, currentValue) {
			if (field.type === "bool") {
				return buildBoolControl(parent, schemaId, field, currentValue);
			}
			if (field.type === "number") {
				return buildNumberControl(parent, schemaId, field, currentValue);
			}
			if (field.type === "select") {
				return buildSelectControl(parent, schemaId, field, currentValue);
			}
			if (field.type === "hotkey") {
				return buildHotkeyControl(parent, schemaId, field, currentValue);
			}
			return null;
		},
	};
})();
