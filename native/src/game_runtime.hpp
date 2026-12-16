#pragma once
#include "game_memory.hpp"
#include "combat.hpp"
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

namespace dx::game {
struct Config {
    bool overlay=true,heroes=true,items=true,teleports=true,minimap=true,markers=true,wards=true;
    bool maphack_particles=true,projectiles=true,alert_feed=true;
    bool farm=false,farm_hold_mode=false,farm_shop_guard=true,last_hit=true,deny=true,neutrals=true,combo=false,prediction=true;
    bool names=false,health_bars=false,mana_bars=true,ability_icons=true,cooldowns_only=false,show_allies=false,show_enemies=true,show_hud=true;
    bool camera_enabled=false,camera_disable_fog=true,camera_override_farz=true;
    bool visible_by_enemy=true,range_attack=true,range_blink=true,range_xp=false,range_towers=true,range_wards=true;
    bool roshan_hud=true,rune_markers=true,hero_status_badges=true;
    bool kill_indicator=true,kill_steal=false,enemy_cast_alert=true;
    bool auto_save=false,auto_save_heal=true,auto_save_phys=true,auto_save_dispel=true,auto_save_reflect=true,auto_save_bkb=false;
    int farm_key=VK_F6,combo_key=VK_F10;
    float farm_radius=1100,farm_mouse_pause_ms=240;
    float latency_ms=80,safety_damage=2,map_size=240;
    float overlay_scale=1,overlay_opacity=.88f,combo_target_radius=300,combo_delay_ms=150;
    float camera_distance=1550,camera_pitch=60,auto_save_hp_pct=25;
    std::unordered_map<std::string,std::string> combo_profiles{{"npc_dota_hero_magnataur","R!,Q,E"}};
};
enum class FarmState {Off,WaitingClient,MissingProjection,MissingBindings,InactiveGame,MissingHero,Dead,Channeling,UserBusy,PendingHit,Windup,NoCreeps,Offscreen,WaitingHealth,Ready,InputRejected};
struct KillPlan {
    bool valid=false,lethal=false,in_range=false,no_target=false;
    int slot=-1;
    std::string item_name;
    float damage=0,deficit=0,range=0;
};
struct SaveAction {
    int slot=-1;
    std::string item_name;
    std::string reason;
    bool self_target=false;
};
struct Status {
    uint64_t commands=0;int target=-1;std::string last_action;bool key_bindings_loaded=false;
    FarmState farm_state=FarmState::Off;
    int nearby_creeps=0,onscreen_creeps=0,observed_target=-1;
    float observed_health=0,predicted_health=0,hit_damage=0,one_hit_threshold=0,impact_ms=0;
    bool visible_to_enemy=false,visible_via_truesight=false,camera_active=false;
};
struct Binding {WORD key=0;bool quick=false;};
class Input {
public:
    bool load_bindings();
    bool attack(DWORD pid,const Vec3& position,const World& world,bool select);
    bool stop(DWORD pid);
    bool cast(DWORD pid,const Vec3& position,const World& world,const std::string& action,bool select);
    bool cast_instant(DWORD pid,const std::string& action,bool select);
    const std::string& error()const{return error_;}
    HWND window(DWORD pid);
private:
    bool tap(WORD key);
    bool click(DWORD flags);
    bool move(POINT at);
    bool focus(DWORD pid)const;
    bool target(DWORD pid,const Vec3& position,const World& world,POINT& point);
    std::unordered_map<std::string,Binding> bindings_;
    HWND window_=nullptr;
    DWORD pid_=0;
    std::string error_;
    bool ready_=false;
};
class Runtime {
public:
    Runtime();
    ~Runtime();
    World snapshot()const;
    World snapshot_live()const;
    bool live_meta(DWORD& pid,int& local_index,bool& overlay_enabled)const;
    Status status()const;
    Config config()const;
    void configure(const Config& config);
private:
    void run();
    void update_events(World& world,const Config& config);
    void push_alert(const Alert& alert);
    void automate(const World& world,const Config& config);
    void farm(const World& world,const Config& config);
    struct TrackedFog {FogEvent ev;std::chrono::steady_clock::time_point first_seen,last_seen;};
    struct TrackedAlert {Alert alert;std::chrono::steady_clock::time_point created;};
    mutable std::mutex mutex_;
    mutable std::mutex fast_mutex_;
    FastFrameReader fast_;
    World world_;
    Status status_;
    Config config_;
    std::unordered_map<uint64_t,TrackedFog> fog_cache_;
    std::vector<TrackedAlert> alert_feed_;
    std::atomic<bool> stop_{false};
    std::chrono::steady_clock::time_point last_command_{},last_poll_{},last_utility_{};
    std::chrono::steady_clock::time_point attack_pending_{},last_mouse_move_{},last_script_mouse_{};
    POINT last_mouse_pos_{};
    bool has_mouse_pos_=false;
    int previous_target_=-1;
    bool held_=false,combo_held_=false;
    bool stop_after_hit_=false;
    Input input_;
    CombatTracker combat_;
    std::thread worker_;
};
const Unit* choose_farm_target(const World& world,const Config& config,float width=0,float height=0);
bool cursor_in_ui_zone(float x,float y,float width,float height);
float physical_damage(float damage,float armor);
float magical_damage(float damage,float magic_resist);
bool unit_has_state(uint64_t unit_state,int bit);
bool is_unit_target_spell(const std::string& name);
bool is_dangerous_aoe_spell(const std::string& name);
bool enemy_facing_target(const Unit& enemy,const Unit& target,float max_angle_deg=65.0f);
KillPlan evaluate_kill_steal(const Unit& local,const Unit& enemy);
SaveAction choose_auto_save_action(const World& world,const Config& config);
int choose_auto_save_slot(const World& world,const Config& config);
bool local_visible_to_enemy(const World& world,bool& via_truesight);
std::string combo_sequence(const Config& config,const std::string& hero);
bool combo_step_ready(const Unit& local,const std::string& action);
nlohmann::json config_json(const Config& config);
Config read_config(const nlohmann::json& json);
std::string hotkey_name(int key);
}
