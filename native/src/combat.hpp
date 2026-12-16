#pragma once
#include "game_memory.hpp"
#include <deque>
#include <filesystem>

namespace dx::game {
struct Config;
struct HitForecast {float damage=0,impact=0,health=0,threshold=0;bool valid=false,lethal=false;};
HitForecast forecast_hit(const Unit& attacker,const Unit& target,const Config& config);
bool overlay_hero(const Unit& unit);
class CombatTracker {
public:
    void load(const std::filesystem::path& file);
    void update(World& world,float now);
private:
    struct Sample{float time;int health;};
    struct Track{std::deque<Sample> health;float last_seen=0,last_attack=0,period=0,attack_observed_at=0;bool saw_attack=false;};
    std::unordered_map<uint32_t,Track> tracks_;
    nlohmann::json heroes_;
    nlohmann::json items_;
};
}
