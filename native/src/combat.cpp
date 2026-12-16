#include "combat.hpp"
#include "game_runtime.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>

namespace dx::game {
bool overlay_hero(const Unit& unit){return unit.hero&&unit.alive&&unit.health>0&&!unit.illusion&&!unit.secondary&&!unit.dormant;}
void CombatTracker::load(const std::filesystem::path& file){
    std::ifstream input(file);if(!input)return;
    auto data=nlohmann::json::parse(input,nullptr,false);if(!data.is_object())return;
    for(const auto& hero:data)if(hero.is_object()&&hero.contains("name"))heroes_[hero["name"].get<std::string>()]=hero;
    std::ifstream item_file(file.parent_path()/"combat_items.json");
    if(item_file){auto parsed=nlohmann::json::parse(item_file,nullptr,false);if(parsed.is_object())items_=std::move(parsed);}
}
void CombatTracker::update(World& world,float now){
    for(auto& unit:world.units){
        auto identity=unit.handle?unit.handle:static_cast<uint32_t>(unit.index);
        auto& track=tracks_[identity];track.last_seen=now;
        if(!unit.alive||unit.dormant){track.health.clear();continue;}
        if(heroes_.contains(unit.name)){
            const auto& hero=heroes_[unit.name];
            unit.attack_point=hero.value("attack_point",.3f);
            unit.projectile_speed=hero.value("projectile_speed",0.0f);
        }
        for(const auto& item:unit.items)if(item.slot>=0&&item.slot<6){
            auto name=item.name.starts_with("item_")?item.name.substr(5):item.name;
            if(!items_.contains(name))continue;
            const auto& data=items_[name];if(!data.contains("attrib")||!data["attrib"].is_array())continue;
            for(const auto& attr:data["attrib"]){
                auto key=attr.value("key",std::string());float value=0;
                try{if(attr.contains("value")&&attr["value"].is_string())value=std::stof(attr["value"].get<std::string>());}catch(...){continue;}
                if(key=="bonus_attack_speed")unit.attack_speed+=value;
                if((name=="quelling_blade"&&key==(unit.ranged?"damage_bonus_ranged":"damage_bonus"))||
                   (name=="bfury"&&key==(unit.ranged?"quelling_bonus_ranged":"quelling_bonus")))unit.creep_bonus=std::max(unit.creep_bonus,value);
            }
        }
        unit.base_attack_time=std::clamp(unit.base_attack_time,.2f,4.0f);
        float estimate=unit.base_attack_time*100/std::clamp(unit.attack_speed,20.0f,700.0f);
        if(unit.last_attack>track.last_attack+.01f){
            float period=unit.last_attack-track.last_attack;
            track.period=track.last_attack>0&&period>=.15f&&period<=estimate*1.25f?period:0;
            if(track.last_attack>0){track.saw_attack=true;track.attack_observed_at=now;}
            track.last_attack=unit.last_attack;
        }
        float replicated_elapsed=unit.simulation_time-unit.last_attack;
        if(unit.simulation_time>0&&unit.last_attack>0&&replicated_elapsed>=0&&replicated_elapsed<30){unit.attack_clock_known=true;unit.attack_elapsed=replicated_elapsed;}
        if(track.saw_attack){unit.attack_clock_known=true;unit.attack_elapsed=std::max(0.0f,now-track.attack_observed_at);}
        // Observed attack intervals include item/buff IAS that is absent from base IAS.
        unit.attack_period=track.period>0&&unit.attack_clock_known&&unit.attack_elapsed<3?track.period:estimate;
        unit.attack_point=std::clamp(unit.attack_point*unit.attack_period/unit.base_attack_time,.04f,1.0f);
        auto& history=track.health;
        if(!history.empty()&&(now<=history.back().time||now-history.back().time>.3f||unit.health>history.back().health+20))history.clear();
        history.push_back({now,unit.health});
        while(history.size()>1&&now-history.front().time>.85f)history.pop_front();
        int drops=0;float last_drop=0;
        for(size_t i=1;i<history.size();i++)if(history[i].health<history[i-1].health-1){drops++;last_drop=history[i].time;}
        if(history.size()>2&&drops>=2&&now-last_drop<.30f&&now-history.front().time>.20f){
            unit.health_rate=std::min(0.0f,(unit.health-history.front().health)/(now-history.front().time));
            unit.health_trend=unit.health_rate<0;
        }
    }
    for(auto it=tracks_.begin();it!=tracks_.end();)if(now-it->second.last_seen>3)it=tracks_.erase(it);else ++it;
}
HitForecast forecast_hit(const Unit& attacker,const Unit& target,const Config& config){
    HitForecast result;
    if(!attacker.alive||attacker.dormant||attacker.channeling||!target.alive||target.dormant||!target.creep)return result;
    if(attacker.ranged&&attacker.projectile_speed<=0)return result;
    float gap=distance(attacker.position,target.position);
    float reach=std::max(100.0f,attacker.attack_range)+std::clamp(attacker.hull,0.0f,80.0f)+std::clamp(target.hull,0.0f,80.0f);
    float walk=std::max(0.0f,gap-reach)/std::max(100.0f,attacker.move_speed);
    float elapsed=attacker.simulation_time-attacker.last_attack;
    if(attacker.attack_clock_known)elapsed=attacker.attack_elapsed;
    float cooldown=attacker.last_attack>0&&(attacker.attack_clock_known||attacker.simulation_time>0)&&elapsed>=0?std::max(0.0f,attacker.attack_period-elapsed):0;
    float flight=attacker.ranged&&attacker.projectile_speed>0?std::min(gap,reach)/attacker.projectile_speed:0;
    result.impact=std::max(walk,cooldown)+attacker.attack_point+flight+config.latency_ms*.001f+.04f;
    if(!std::isfinite(result.impact)||result.impact>1.6f||gap>config.farm_radius)return result;
    float bonus=target.team!=attacker.team?attacker.creep_bonus:0;
    result.damage=std::max(0.0f,physical_damage(std::max(0.0f,attacker.damage_min+bonus),target.armor));
    result.threshold=std::max(0.0f,result.damage-config.safety_damage-std::max(0.0f,target.health_regen)*result.impact);
    float horizon=config.prediction?std::min(.6f,result.impact):0;
    result.health=target.health+(target.health_trend?target.health_rate*horizon:std::max(0.0f,target.health_regen)*result.impact);
    result.valid=result.health>0;
    result.lethal=result.valid&&target.health<=result.threshold&&result.health<=result.damage-config.safety_damage;
    return result;
}
}
