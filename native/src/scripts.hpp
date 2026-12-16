#pragma once
#include "core.hpp"
#include <memory>
#include <vector>
struct lua_State;
namespace dx {
struct Script {
    std::string name, error;
    bool enabled = true;
    std::vector<std::pair<std::string, std::string>> rows;
    lua_State* vm = nullptr;
    int reference = -1;
    ~Script();
};
class Scripts {
public:
    void reload(const std::filesystem::path& directory, const Json& enabled);
    void update(const Snapshot& snapshot);
    std::vector<std::unique_ptr<Script>> modules;
private:
    void load(const std::filesystem::path& file, bool enabled);
};
}
