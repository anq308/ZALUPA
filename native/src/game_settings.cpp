#include "game_runtime.hpp"
#include <algorithm>
#include <cmath>

namespace dx::game {
nlohmann::json config_json(const Config& c){
    return {{"overlay",c.overlay},{"heroes",c.heroes},{"items",c.items},{"teleports",c.teleports},{"minimap",c.minimap},{"markers",c.markers},{"wards",c.wards},
        {"maphack_particles",c.maphack_particles},{"projectiles",c.projectiles},{"alert_feed",c.alert_feed},
        {"farm",c.farm},{"farm_hold_mode",c.farm_hold_mode},{"farm_shop_guard",c.farm_shop_guard},{"last_hit",c.last_hit},{"deny",c.deny},{"neutrals",c.neutrals},{"combo",c.combo},{"prediction",c.prediction},
        {"names",c.names},{"health_bars",c.health_bars},{"mana_bars",c.mana_bars},{"ability_icons",c.ability_icons},{"cooldowns_only",c.cooldowns_only},{"show_allies",c.show_allies},{"show_enemies",c.show_enemies},{"show_hud",c.show_hud},
        {"camera_enabled",c.camera_enabled},{"camera_disable_fog",c.camera_disable_fog},{"camera_override_farz",c.camera_override_farz},
        {"visible_by_enemy",c.visible_by_enemy},{"range_attack",c.range_attack},{"range_blink",c.range_blink},{"range_xp",c.range_xp},{"range_towers",c.range_towers},{"range_wards",c.range_wards},
        {"roshan_hud",c.roshan_hud},{"rune_markers",c.rune_markers},{"hero_status_badges",c.hero_status_badges},
        {"kill_indicator",c.kill_indicator},{"kill_steal",c.kill_steal},{"enemy_cast_alert",c.enemy_cast_alert},
        {"auto_save",c.auto_save},{"auto_save_heal",c.auto_save_heal},{"auto_save_phys",c.auto_save_phys},{"auto_save_dispel",c.auto_save_dispel},{"auto_save_reflect",c.auto_save_reflect},{"auto_save_bkb",c.auto_save_bkb},
        {"farm_key",c.farm_key},{"combo_key",c.combo_key},{"farm_radius",c.farm_radius},{"farm_mouse_pause_ms",c.farm_mouse_pause_ms},{"latency_ms",c.latency_ms},{"safety_damage",c.safety_damage},{"map_size",c.map_size},
        {"overlay_scale",c.overlay_scale},{"overlay_opacity",c.overlay_opacity},{"combo_target_radius",c.combo_target_radius},{"combo_delay_ms",c.combo_delay_ms},
        {"camera_distance",c.camera_distance},{"camera_pitch",c.camera_pitch},{"auto_save_hp_pct",c.auto_save_hp_pct},{"combo_profiles",c.combo_profiles}};
}
Config read_config(const nlohmann::json& j){
    Config c;if(!j.is_object())return c;
    auto flag=[&](const char* key,bool& v){if(j.contains(key)&&j[key].is_boolean())v=j[key].get<bool>();};
    flag("overlay",c.overlay);flag("heroes",c.heroes);flag("items",c.items);flag("teleports",c.teleports);flag("minimap",c.minimap);flag("markers",c.markers);flag("wards",c.wards);
    flag("maphack_particles",c.maphack_particles);flag("projectiles",c.projectiles);flag("alert_feed",c.alert_feed);
    flag("farm",c.farm);flag("farm_hold_mode",c.farm_hold_mode);flag("farm_shop_guard",c.farm_shop_guard);flag("last_hit",c.last_hit);flag("deny",c.deny);flag("neutrals",c.neutrals);flag("combo",c.combo);flag("prediction",c.prediction);
    flag("names",c.names);flag("health_bars",c.health_bars);flag("mana_bars",c.mana_bars);flag("ability_icons",c.ability_icons);flag("cooldowns_only",c.cooldowns_only);flag("show_allies",c.show_allies);flag("show_enemies",c.show_enemies);flag("show_hud",c.show_hud);
    flag("camera_enabled",c.camera_enabled);flag("camera_disable_fog",c.camera_disable_fog);flag("camera_override_farz",c.camera_override_farz);
    flag("visible_by_enemy",c.visible_by_enemy);flag("range_attack",c.range_attack);flag("range_blink",c.range_blink);flag("range_xp",c.range_xp);flag("range_towers",c.range_towers);flag("range_wards",c.range_wards);
    flag("roshan_hud",c.roshan_hud);flag("rune_markers",c.rune_markers);flag("hero_status_badges",c.hero_status_badges);
    flag("kill_indicator",c.kill_indicator);flag("kill_steal",c.kill_steal);flag("enemy_cast_alert",c.enemy_cast_alert);
    flag("auto_save",c.auto_save);flag("auto_save_heal",c.auto_save_heal);flag("auto_save_phys",c.auto_save_phys);flag("auto_save_dispel",c.auto_save_dispel);flag("auto_save_reflect",c.auto_save_reflect);flag("auto_save_bkb",c.auto_save_bkb);
    auto number=[&](const char* key,float& v,float lo,float hi){if(j.contains(key)&&j[key].is_number()){auto n=j[key].get<float>();if(std::isfinite(n))v=std::clamp(n,lo,hi);}};
    number("farm_radius",c.farm_radius,200,3000);number("farm_mouse_pause_ms",c.farm_mouse_pause_ms,0,600);number("latency_ms",c.latency_ms,0,300);number("safety_damage",c.safety_damage,0,15);number("map_size",c.map_size,180,360);
    number("overlay_scale",c.overlay_scale,.7f,1.6f);number("overlay_opacity",c.overlay_opacity,.3f,1);number("combo_target_radius",c.combo_target_radius,80,800);number("combo_delay_ms",c.combo_delay_ms,50,600);
    number("camera_distance",c.camera_distance,900,3000);number("camera_pitch",c.camera_pitch,40,85);number("auto_save_hp_pct",c.auto_save_hp_pct,5,60);
    auto key=[&](const char* name,int& value){if(j.contains(name)&&j[name].is_number_integer()){auto v=j[name].get<int>();if(v>=VK_F1&&v<=VK_F12&&v!=VK_F8&&v!=VK_F9)value=v;}};
    key("farm_key",c.farm_key);key("combo_key",c.combo_key);if(c.combo_key==c.farm_key)c.combo_key=c.farm_key==VK_F10?VK_F7:VK_F10;
    if(j.contains("combo_profiles")&&j["combo_profiles"].is_object()){
        for(auto it=j["combo_profiles"].begin();it!=j["combo_profiles"].end();++it)if(it.key().starts_with("npc_dota_hero_")&&it.value().is_string()){
            auto value=it.value().get<std::string>();if(value.size()<192)c.combo_profiles[it.key()]=std::move(value);
        }
    }else if(j.contains("sequence")&&j["sequence"].is_string()){
        auto value=j["sequence"].get<std::string>();if(value.size()<192)c.combo_profiles["npc_dota_hero_magnataur"]=std::move(value);
    }
    return c;
}
std::string hotkey_name(int key){return key>=VK_F1&&key<=VK_F24?"F"+std::to_string(key-VK_F1+1):"?";}
}
