#pragma once
#include "core.hpp"
#include "scripts.hpp"
#include "assets.hpp"
#include "game_runtime.hpp"
#include <windows.h>
#include <array>
#include <unordered_map>
#include <imgui.h>
namespace dx {
class Dashboard {
public:
    Dashboard(const std::filesystem::path& root, Settings& settings, StateStore& store, GsiServer& server, HWND window, ID3D11Device* device);
    void draw();
    void reload();
    void open_page(int page) { page_ = std::clamp(page,0,8); }
    void open_feature_tab(int tab,int subtab=0) { feature_tab_ = std::clamp(tab,0,6); visual_tab_ = std::clamp(subtab,0,2); select_feature_tab_ = true; }
    bool farm_hotkey_ok() const { return farm_hotkey_ok_; }
    void set_farm_hotkey_ok(bool ok) { farm_hotkey_ok_ = ok; }
    game::Runtime& runtime(){return game_;}
    void draw_game_overlay(float width,float height);
    void toggle_farm();
private:
    const char* tr(const char* ru, const char* en, const char* zh) const;
    const char* page_title(int page) const;
    void overview(const Snapshot& snapshot);
    void connection(const Snapshot& snapshot);
    void modules();
    void abilities(const Snapshot& snapshot);
    void inventory(const Snapshot& snapshot);
    void preferences();
    void players();
    void game_map();
    void automation();
    void persist_game();
    std::string farm_state(game::FarmState state,int farm_key=VK_F6)const;
    void draw_world_map(const game::World& world,ImDrawList* draw,ImVec2 origin,float size);
    void draw_hero_annotation(const game::World& world,const game::Unit& hero,ImDrawList* draw,float x,float y,const game::Config& config);
    void feature_farm(game::Config& config,const game::World& world,const game::Status& status,bool& changed);
    void feature_combo(game::Config& config,const game::World& world,bool& changed);
    void feature_camera(game::Config& config,const game::World& world,const game::Status& status,bool& changed);
    void feature_visuals(game::Config& config,const game::World& world,bool& changed);
    void feature_combat(game::Config& config,const game::World& world,const game::Status& status,bool& changed);
    void feature_profiles();
    void feature_diagnostics(const game::World& world,const game::Status& status);
    bool apply_game_config(const game::Config& config);
    std::string hero_ability_name(const game::World& world,const std::string& hero,const std::string& slot_key)const;
    std::string hero_item_name(const game::World& world,int slot_index)const;
    void navigation(const Snapshot& snapshot,float rail_width,float sidebar_width,float height);
    void topbar(float width,float left);
    void notify(const char* ru,const char* en,const char* zh);
    void failure(const std::exception& error);
    void icon(const std::string& kind,const std::string& name,ImVec2 size,const char* fallback);
    void hero_card(const Snapshot& snapshot);
    std::string skill_name(const std::string& name,const Json& hero) const;
    std::string metric_name(const std::string& name) const;
    std::string item_name(const std::string& name) const;
    void persist();
    std::filesystem::path root_;
    Settings& settings_;
    StateStore& store_;
    GsiServer& server_;
    HWND window_;
    Scripts scripts_;
    Assets assets_;
    Json item_names_ = Json::object();
    std::unordered_map<std::string,std::array<std::string,6>> hero_abilities_;
    game::Runtime game_;
    char combo_sequence_[192]{};
    std::string combo_hero_ = "npc_dota_hero_magnataur";
    std::vector<std::pair<std::string,std::string>> hero_catalog_;
    int feature_tab_=0,visual_tab_=0,profile_slot_=0;
    bool select_feature_tab_=false;
    bool farm_hotkey_ok_=false;
    char hero_filter_[96]{};
    char sidebar_hero_filter_[64]{};
    Clock::time_point updated_{};
    Clock::time_point message_time_{};
    std::array<std::string,3> message_;
    int proposed_port_;
    int page_ = 8;
    char search_[192]{};
    char dota_path_[1024]{};
};
}
