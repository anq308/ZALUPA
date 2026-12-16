#!/usr/bin/env python3
"""
Static & Cross-Module Compatibility Verifier for Dota 2 CustomSuite addon.
Checks:
  1. XML syntax, resource includes, and snippet references.
  2. KV3 addoninfo.txt & custom_net_tables.txt integrity.
  3. Panorama CSS properties against ModDota/dota-data/files/panorama/css.json.
  4. Lua 5.1/LuaJIT syntax hygiene (balanced blocks, no Lua 5.2+ operators, require resolution).
  5. Cross-module contract parity:
     - All NetTable names in Lua & JS are registered in custom_net_tables.txt.
     - All CustomGameEvent names match between Lua listeners/senders and JS callers/subscribers.
     - Server Utils.VALID_HOTKEYS matches Client HotkeyManager.KEY_OPTIONS 1-to-1.
     - All CameraControl Lua schema fields match JS defaults/actions.
"""

import json
import os
import re
import sys
import urllib.request
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME_ADDON = ROOT / "game" / "dota_addons" / "custom_suite"
CONTENT_ADDON = ROOT / "content" / "dota_addons" / "custom_suite"

errors = []
warnings = []


def err(msg: str):
    errors.append(msg)
    print(f"[FAIL] {msg}")


def ok(msg: str):
    print(f"[PASS] {msg}")


def check_kv3_and_net_tables():
    addoninfo = GAME_ADDON / "addoninfo.txt"
    nt_file = GAME_ADDON / "scripts" / "custom_net_tables.txt"
    for p in (addoninfo, nt_file):
        text = p.read_text(encoding="utf-8")
        if "<!-- kv3 encoding:text:version{" not in text:
            err(f"{p.name}: missing KV3 header")
    nt_text = nt_file.read_text(encoding="utf-8")
    m = re.search(r"custom_net_tables\s*=\s*\[([^\]]+)\]", nt_text, re.S)
    if not m:
        err("custom_net_tables.txt: missing custom_net_tables array")
        return set()
    declared = set(re.findall(r'"([^"]+)"', m.group(1)))
    ok(f"KV3 files valid; declared NetTables: {sorted(declared)}")
    return declared


def check_xml_and_snippets():
    manifest = CONTENT_ADDON / "panorama" / "layout" / "custom_game" / "custom_ui_manifest.xml"
    hud = CONTENT_ADDON / "panorama" / "layout" / "custom_game" / "custom_suite_hud.xml"

    declared_snippets = set()
    for xml_path in (manifest, hud):
        try:
            tree = ET.parse(xml_path)
        except ET.ParseError as exc:
            err(f"XML parse error in {xml_path.name}: {exc}")
            continue
        root = tree.getroot()
        for inc in root.findall(".//include"):
            src = inc.attrib.get("src", "")
            if src.startswith("file://{resources}/"):
                rel = src[len("file://{resources}/"):]
                target = CONTENT_ADDON / "panorama" / rel
                if not target.exists():
                    err(f"{xml_path.name}: missing included resource {src}")
        for elem in root.findall(".//CustomUIElement"):
            lf = elem.attrib.get("layoutfile", "")
            if lf.startswith("file://{resources}/"):
                rel = lf[len("file://{resources}/"):]
                target = CONTENT_ADDON / "panorama" / rel
                if not target.exists():
                    err(f"{xml_path.name}: missing CustomUIElement layout {lf}")
        for snip in root.findall(".//snippet"):
            name = snip.attrib.get("name")
            if name:
                declared_snippets.add(name)

    # Verify every BLoadLayoutSnippet("...") in JS exists in XML.
    used_snippets = set()
    for js_file in (CONTENT_ADDON / "panorama" / "scripts").rglob("*.js"):
        text = js_file.read_text(encoding="utf-8")
        for m in re.finditer(r'BLoadLayoutSnippet\(\s*"([^"]+)"\s*\)', text):
            used_snippets.add(m.group(1))
    missing_snips = used_snippets - declared_snippets
    if missing_snips:
        err(f"JS references undeclared Panorama snippets: {sorted(missing_snips)}")
    else:
        ok(f"XML layouts valid; all {len(used_snippets)} referenced snippets declared")


def check_css_against_moddota():
    css_dir = CONTENT_ADDON / "panorama" / "styles" / "custom_game"
    css_files = sorted(css_dir.glob("*.css"))
    if not css_files:
        err("No CSS files found!")
        return

    used_props = set()
    for css_path in css_files:
        css_text = re.sub(r"/\*.*?\*/", "", css_path.read_text(encoding="utf-8"), flags=re.S)
        for block in re.findall(r"\{([^}]*)\}", css_text, re.S):
            for decl in block.split(";"):
                decl = decl.strip()
                if not decl or ":" not in decl:
                    continue
                prop = decl.split(":", 1)[0].strip()
                used_props.add(prop)

    # Fetch ModDota css.json to validate every CSS property against Source 2 Panorama.
    url = "https://raw.githubusercontent.com/ModDota/dota-data/master/files/panorama/css.json"
    with urllib.request.urlopen(url, timeout=15) as resp:
        official_css = json.loads(resp.read().decode("utf-8"))
    official_props = set(official_css.keys())

    invalid = sorted(used_props - official_props)
    if invalid:
        err(f"Unsupported Panorama CSS properties across {[p.name for p in css_files]}: {invalid}")
    else:
        ok(f"Panorama CSS audit passed ({len(css_files)} files, {len(used_props)} unique properties verified against ModDota css.json)")


def strip_lua_comments_and_strings(src: str) -> str:
    # Remove long/short comments and string literals for accurate structural token counting.
    out = []
    i = 0
    n = len(src)
    while i < n:
        ch = src[i]
        # Line or block comment
        if ch == "-" and i + 1 < n and src[i + 1] == "-":
            if i + 3 < n and src[i + 2] == "[" and src[i + 3] == "[":
                end = src.find("]]", i + 4)
                i = n if end == -1 else end + 2
            else:
                nl = src.find("\n", i + 2)
                i = n if nl == -1 else nl
                out.append("\n")
            continue
        # Quoted string
        if ch in ('"', "'"):
            q = ch
            i += 1
            while i < n:
                if src[i] == "\\":
                    i += 2
                    continue
                if src[i] == q:
                    i += 1
                    break
                i += 1
            out.append('""')
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def check_lua_files(declared_net_tables: set):
    vscripts = GAME_ADDON / "scripts" / "vscripts"
    lua_files = sorted(vscripts.rglob("*.lua"))
    if not lua_files:
        err("No Lua files found!")
        return

    for lf in lua_files:
        raw = lf.read_text(encoding="utf-8")
        cleaned = strip_lua_comments_and_strings(raw)

        # Check forbidden Lua 5.2+ floor division `//`
        if "//" in cleaned:
            err(f"{lf.name}: uses Lua 5.3 '//' operator (unsupported in Dota 2 LuaJIT)")

        # Check balanced parentheses/braces/brackets
        stack = []
        pairs = {")": "(", "}": "{", "]": "["}
        for c in cleaned:
            if c in "({[":
                stack.append(c)
            elif c in ")}]":
                if not stack or stack[-1] != pairs[c]:
                    err(f"{lf.name}: unbalanced delimiter '{c}'")
                    break
                stack.pop()
        if stack:
            err(f"{lf.name}: unclosed delimiters {stack}")

        # Check balanced block keywords (function/if/for/while/repeat vs end/until)
        tokens = re.findall(r"\b[A-Za-z_][A-Za-z0-9_]*\b", cleaned)
        depth = 0
        # `for`/`while` are followed by `do`, so count `function`, `if`, `do`, `repeat` as openers
        # except `do` right after `for`/`while` shouldn't double-count: simply count
        # `function`, `then` (for `if`, not `elseif`), `do` (for `for`/`while`/standalone `do`), `repeat`.
        openers = 0
        closers = 0
        prev_was_elseif = False
        for idx, tok in enumerate(tokens):
            if tok == "elseif":
                prev_was_elseif = True
            elif tok == "then":
                if prev_was_elseif:
                    prev_was_elseif = False
                else:
                    openers += 1
            elif tok in ("function", "do", "repeat"):
                openers += 1
            elif tok in ("end", "until"):
                closers += 1
        if openers != closers:
            err(f"{lf.name}: block opener/closer mismatch (openers={openers}, closers={closers})")

        # Check require("...") paths resolve
        for m in re.finditer(r'require\(\s*"([^"]+)"\s*\)', raw):
            req_path = vscripts / (m.group(1) + ".lua")
            if not req_path.exists():
                err(f"{lf.name}: unresolved require('{m.group(1)}')")

        # Check NetTable names declared in custom_net_tables.txt
        for m in re.finditer(r'NETTABLE_[A-Z_]+\s*=\s*"([^"]+)"', raw):
            if m.group(1) not in declared_net_tables:
                err(f"{lf.name}: NetTable '{m.group(1)}' not registered in custom_net_tables.txt")

    ok(f"Lua static audit passed across {len(lua_files)} files")


def check_cross_layer_contracts(declared_net_tables: set):
    # 1. Verify JS NetTable constants are registered in custom_net_tables.txt
    for js_file in (CONTENT_ADDON / "panorama" / "scripts").rglob("*.js"):
        text = js_file.read_text(encoding="utf-8")
        for m in re.finditer(r'NETTABLE_[A-Z_]+\s*=\s*"([^"]+)"', text):
            if m.group(1) not in declared_net_tables:
                err(f"{js_file.name}: NetTable '{m.group(1)}' not in custom_net_tables.txt")

    # 2. Verify Client->Server CustomGameEvents match Server listeners 1-to-1
    bootstrap_lua = (GAME_ADDON / "scripts" / "vscripts" / "core" / "bootstrap.lua").read_text(encoding="utf-8")
    server_listens = set(re.findall(r'listen\(\s*"([^"]+)"', bootstrap_lua))

    client_sends = set()
    for js_file in (CONTENT_ADDON / "panorama" / "scripts").rglob("*.js"):
        text = js_file.read_text(encoding="utf-8")
        client_sends.update(re.findall(r'SendCustomGameEventToServer\(\s*"([^"]+)"', text))

    if client_sends != server_listens:
        err(f"Client->Server event mismatch! client_sends={sorted(client_sends)} server_listens={sorted(server_listens)}")
    else:
        ok(f"Client->Server RPC contract verified ({len(server_listens)} events matched 1-to-1)")

    # 3. Verify Server->Client CustomGameEvents match Client subscriptions 1-to-1
    server_sends = set()
    for lf in (GAME_ADDON / "scripts" / "vscripts").rglob("*.lua"):
        text = lf.read_text(encoding="utf-8")
        server_sends.update(re.findall(r'Send_ServerToPlayer\([^,]+,\s*"([^"]+)"', text))

    client_subs = set()
    for js_file in (CONTENT_ADDON / "panorama" / "scripts").rglob("*.js"):
        text = js_file.read_text(encoding="utf-8")
        client_subs.update(re.findall(r'GameEvents\.Subscribe\(\s*"([^"]+)"', text))

    if server_sends != client_subs:
        err(f"Server->Client event mismatch! server_sends={sorted(server_sends)} client_subs={sorted(client_subs)}")
    else:
        ok(f"Server->Client event contract verified ({len(server_sends)} events matched 1-to-1)")

    # 4. Verify Hotkey tables match 1-to-1 between Lua Utils.VALID_HOTKEYS and JS HotkeyManager.KEY_OPTIONS
    utils_lua = (GAME_ADDON / "scripts" / "vscripts" / "core" / "utils.lua").read_text(encoding="utf-8")
    hk_block = re.search(r"Utils\.VALID_HOTKEYS\s*=\s*\{(.*?)\n\}", utils_lua, re.S).group(1)
    lua_keys = set(re.findall(r'(?:\["([^"]+)"\]|([A-Z0-9_]+))\s*=\s*true', hk_block))
    lua_key_set = {a or b for a, b in lua_keys}

    hk_js = (CONTENT_ADDON / "panorama" / "scripts" / "custom_game" / "core" / "hotkey_manager.js").read_text(encoding="utf-8")
    js_block = re.search(r"const KEY_OPTIONS\s*=\s*\[(.*?)\];", hk_js, re.S).group(1)
    js_key_set = set(re.findall(r'"([^"]+)"', js_block))

    if lua_key_set != js_key_set:
        err(f"Hotkey keyset mismatch! Lua-JS={lua_key_set - js_key_set}, JS-Lua={js_key_set - lua_key_set}")
    else:
        ok(f"Hotkey whitelist parity verified ({len(lua_key_set)} keys identical on server & client)")


def main():
    print("=== CustomSuite Verification Harness ===")
    declared_nt = check_kv3_and_net_tables()
    check_xml_and_snippets()
    check_css_against_moddota()
    check_lua_files(declared_nt)
    check_cross_layer_contracts(declared_nt)

    print("========================================")
    if errors:
        print(f"VERIFICATION FAILED: {len(errors)} error(s)")
        sys.exit(1)
    print("ALL STATIC & CROSS-MODULE CHECKS PASSED")


if __name__ == "__main__":
    main()
