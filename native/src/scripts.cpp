#include "scripts.hpp"
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}
#include <algorithm>
#include <fstream>
#include <iterator>

namespace dx {
Script::~Script() { if (vm) lua_close(vm); }
static void budget(lua_State* L, lua_Debug*) { luaL_error(L, "Instruction budget exceeded (200000 per update)"); }
static int metric(lua_State* L) {
    auto* script = static_cast<Script*>(lua_touserdata(L, lua_upvalueindex(1)));
    auto* label = luaL_checkstring(L, 1);
    auto* value = luaL_checkstring(L, 2);
    if (script->rows.size() < 64) script->rows.emplace_back(std::string(label).substr(0, 256), std::string(value).substr(0, 1024));
    return 0;
}
static void push_json(lua_State* L, const Json& value, int depth = 0) {
    if (depth > 24) { lua_pushnil(L); return; }
    if (value.is_object()) {
        lua_createtable(L, 0, static_cast<int>(value.size()));
        for (auto it = value.begin(); it != value.end(); ++it) {
            lua_pushlstring(L, it.key().data(), it.key().size());
            push_json(L, it.value(), depth + 1);
            lua_settable(L, -3);
        }
    } else if (value.is_array()) {
        lua_createtable(L, static_cast<int>(value.size()), 0);
        for (size_t i = 0; i < value.size(); ++i) { push_json(L, value[i], depth + 1); lua_rawseti(L, -2, i + 1); }
    } else if (value.is_string()) {
        const auto& s = value.get_ref<const std::string&>(); lua_pushlstring(L, s.data(), s.size());
    } else if (value.is_boolean()) lua_pushboolean(L, value.get<bool>());
    else if (value.is_number_integer()) lua_pushinteger(L, value.get<lua_Integer>());
    else if (value.is_number()) lua_pushnumber(L, value.get<double>());
    else lua_pushnil(L);
}
static std::string pop_error(lua_State* L) {
    const char* error = lua_tostring(L, -1);
    std::string result = error ? error : "Unknown Lua error";
    lua_pop(L, 1);
    return result;
}
void Scripts::load(const std::filesystem::path& file, bool enabled) {
    auto script = std::make_unique<Script>();
    script->name = file.filename().string();
    script->enabled = enabled;
    script->vm = luaL_newstate();
    auto* L = script->vm;
    if (!L) { script->error = "Cannot allocate Lua VM"; modules.push_back(std::move(script)); return; }
    // Modules are local, trusted code. Separate states isolate module globals.
    luaL_openlibs(L);
    lua_newtable(L);
    lua_pushlightuserdata(L, script.get());
    lua_pushcclosure(L, metric, 1);
    lua_setfield(L, -2, "metric");
    lua_setglobal(L, "host");
    std::ifstream input(file, std::ios::binary);
    std::string source((std::istreambuf_iterator<char>(input)), {});
    lua_sethook(L, budget, LUA_MASKCOUNT, 200000);
    if (!input || luaL_loadbuffer(L, source.data(), source.size(), script->name.c_str()) != LUA_OK) {
        script->error = input ? pop_error(L) : "Cannot read module";
    } else if (lua_pcall(L, 0, 1, 0) != LUA_OK) {
        script->error = pop_error(L);
    } else if (!lua_istable(L, -1)) {
        script->error = "Module must return a table with an update function";
        lua_pop(L, 1);
    } else {
        lua_getfield(L, -1, "update");
        if (!lua_isfunction(L, -1)) { script->error = "Missing update(state, live) function"; lua_pop(L, 1); }
        else script->reference = luaL_ref(L, LUA_REGISTRYINDEX);
        lua_pop(L, 1);
    }
    lua_sethook(L, nullptr, 0, 0);
    modules.push_back(std::move(script));
}
void Scripts::reload(const std::filesystem::path& directory, const Json& enabled) {
    modules.clear();
    if (!std::filesystem::is_directory(directory)) throw std::runtime_error("Modules directory missing");
    std::vector<std::filesystem::path> paths;
    for (const auto& file : std::filesystem::directory_iterator(directory))
        if (file.is_regular_file() && file.path().extension() == ".lua") paths.push_back(file.path());
    std::sort(paths.begin(), paths.end());
    for (const auto& path : paths) {
        auto key = path.filename().string();
        bool active = !enabled.contains(key) || !enabled.at(key).is_boolean() || enabled.at(key).get<bool>();
        load(path, active);
    }
}
void Scripts::update(const Snapshot& snapshot) {
    for (auto& script : modules) {
        script->rows.clear();
        if (!script->enabled || !script->error.empty() || script->reference < 0) continue;
        auto* L = script->vm;
        lua_rawgeti(L, LUA_REGISTRYINDEX, script->reference);
        push_json(L, snapshot.state);
        lua_pushboolean(L, snapshot.live());
        lua_sethook(L, budget, LUA_MASKCOUNT, 200000);
        if (lua_pcall(L, 2, 0, 0) != LUA_OK) { script->error = pop_error(L); script->rows.clear(); }
        lua_sethook(L, nullptr, 0, 0);
    }
}
}
