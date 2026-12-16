#include "game_runtime.hpp"
#include <fstream>
#include <regex>
#include <sstream>
#include <cmath>
#include <filesystem>
#include <algorithm>

namespace dx::game {
namespace {
WORD key_code(std::string value){
    for(auto& c:value)c=static_cast<char>(toupper(static_cast<unsigned char>(c)));
    if(value.size()==1){char ch=value[0];if((ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9'))return static_cast<WORD>(ch);}
    if(value=="SPACE")return VK_SPACE;
    if(value=="TAB")return VK_TAB;
    if(value=="MOUSE1")return VK_LBUTTON;if(value=="MOUSE2")return VK_RBUTTON;if(value=="MOUSE3")return VK_MBUTTON;
    if(value=="MOUSE4")return VK_XBUTTON1;if(value=="MOUSE5")return VK_XBUTTON2;
    if(value.size()>1&&value[0]=='F'){try{int number=std::stoi(value.substr(1));if(number>=1&&number<=24)return static_cast<WORD>(VK_F1+number-1);}catch(...) {}}
    return 0;
}
std::string utf8(const std::wstring& wide){int size=WideCharToMultiByte(CP_UTF8,0,wide.data(),static_cast<int>(wide.size()),nullptr,0,nullptr,nullptr);std::string out(size,'\0');WideCharToMultiByte(CP_UTF8,0,wide.data(),static_cast<int>(wide.size()),out.data(),size,nullptr,nullptr);return out;}
struct WindowSearch{DWORD pid;HWND result;};
BOOL CALLBACK find_window(HWND window,LPARAM parameter){
    auto* search=reinterpret_cast<WindowSearch*>(parameter);DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    RECT rect{};GetClientRect(window,&rect);
    if(pid==search->pid&&IsWindowVisible(window)&&GetWindow(window,GW_OWNER)==nullptr&&rect.right>200&&rect.bottom>200){search->result=window;return FALSE;}return TRUE;
}
std::string action_binding_name(const std::string& action,bool& no_target){
    std::string step=action;no_target=!step.empty()&&step.back()=='!';if(no_target)step.pop_back();
    if(step=="Q")return "AbilityPrimary1";
    if(step=="W")return "AbilityPrimary2";
    if(step=="E")return "AbilityPrimary3";
    if(step=="R")return "AbilityUltimate";
    if(step=="D")return "AbilitySecondary1";
    if(step=="F")return "AbilitySecondary2";
    if(step.starts_with("item")&&step.size()==5&&step[4]>='1'&&step[4]<='6')return "Inventory"+step.substr(4);
    return {};
}
}
bool Input::load_bindings(){
    ready_=false;bindings_.clear();DWORD account=0,bytes=sizeof account;
    if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam\\ActiveProcess",L"ActiveUser",RRF_RT_REG_DWORD,nullptr,&account,&bytes)!=ERROR_SUCCESS){error_="Cannot determine the active Steam account";return false;}
    wchar_t steam[1024]{};bytes=sizeof steam;
    if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"SteamPath",RRF_RT_REG_SZ,nullptr,steam,&bytes)!=ERROR_SUCCESS){error_="Steam path was not found";return false;}
    auto file=std::filesystem::path(steam)/"userdata"/std::to_string(account)/"570/remote/cfg/dotakeys_personal.lst";
    std::ifstream input(file);if(!input){error_="Cannot read Dota key bindings";return false;}
    std::string source((std::istreambuf_iterator<char>(input)),{});
    if(std::regex_search(source,std::regex(R"re("UseHeroBindings"\s*"1")re"))){error_="Per-hero key bindings require explicit mapping";return false;}
    std::regex record(R"re("([A-Za-z_0-9]+)"\s*\{([^{}]*)\})re");
    std::regex key(R"re("Key"\s*"([^"]+)")re"),mode(R"re("Mode"\s*"([0-9]+)")re");
    for(auto it=std::sregex_iterator(source.begin(),source.end(),record);it!=std::sregex_iterator();++it){
        auto body=(*it)[2].str();std::smatch match;if(!std::regex_search(body,match,key))continue;
        Binding bind;bind.key=key_code(match[1].str());if(std::regex_search(body,match,mode))bind.quick=match[1].str()=="1";
        // The first occurrence is the global binding. Later hero-specific sections are ignored.
        bindings_.try_emplace((*it)[1].str(),bind);
    }
    if(!bindings_["HeroSelect"].key||!bindings_["HeroAttack"].key){error_="HeroSelect or HeroAttack key is unbound";return false;}
    error_.clear();ready_=true;return true;
}
HWND Input::window(DWORD pid){
    if(pid_==pid&&IsWindow(window_))return window_;
    WindowSearch search{pid,nullptr};EnumWindows(find_window,reinterpret_cast<LPARAM>(&search));pid_=pid;window_=search.result;return window_;
}
bool Input::focus(DWORD pid)const{DWORD current=0;GetWindowThreadProcessId(GetForegroundWindow(),&current);return current==pid;}
bool Input::tap(WORD key){
    if(!key)return false;
    if(key==VK_XBUTTON1||key==VK_XBUTTON2||key==VK_MBUTTON||key==VK_LBUTTON||key==VK_RBUTTON){
        INPUT events[2]{};for(auto& event:events)event.type=INPUT_MOUSE;
        if(key==VK_XBUTTON1||key==VK_XBUTTON2){for(auto& event:events)event.mi.mouseData=key==VK_XBUTTON1?XBUTTON1:XBUTTON2;events[0].mi.dwFlags=MOUSEEVENTF_XDOWN;events[1].mi.dwFlags=MOUSEEVENTF_XUP;}
        else if(key==VK_MBUTTON){events[0].mi.dwFlags=MOUSEEVENTF_MIDDLEDOWN;events[1].mi.dwFlags=MOUSEEVENTF_MIDDLEUP;}
        else if(key==VK_LBUTTON){events[0].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;events[1].mi.dwFlags=MOUSEEVENTF_LEFTUP;}
        else{events[0].mi.dwFlags=MOUSEEVENTF_RIGHTDOWN;events[1].mi.dwFlags=MOUSEEVENTF_RIGHTUP;}
        return SendInput(2,events,sizeof(INPUT))==2;
    }
    INPUT events[2]{};for(auto& event:events){event.type=INPUT_KEYBOARD;event.ki.wScan=static_cast<WORD>(MapVirtualKeyW(key,MAPVK_VK_TO_VSC));event.ki.dwFlags=KEYEVENTF_SCANCODE;}
    events[1].ki.dwFlags|=KEYEVENTF_KEYUP;return SendInput(2,events,sizeof(INPUT))==2;
}
bool Input::click(DWORD flags){
    INPUT events[2]{};for(auto& event:events)event.type=INPUT_MOUSE;
    events[0].mi.dwFlags=flags;events[1].mi.dwFlags=flags==MOUSEEVENTF_LEFTDOWN?MOUSEEVENTF_LEFTUP:MOUSEEVENTF_RIGHTUP;
    return SendInput(2,events,sizeof(INPUT))==2;
}
bool Input::move(POINT point){
    int left=GetSystemMetrics(SM_XVIRTUALSCREEN),top=GetSystemMetrics(SM_YVIRTUALSCREEN),width=GetSystemMetrics(SM_CXVIRTUALSCREEN),height=GetSystemMetrics(SM_CYVIRTUALSCREEN);
    INPUT input{};input.type=INPUT_MOUSE;input.mi.dx=static_cast<LONG>((point.x-left)*65535LL/std::max(1,width-1));input.mi.dy=static_cast<LONG>((point.y-top)*65535LL/std::max(1,height-1));
    input.mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;return SendInput(1,&input,sizeof input)==1;
}
bool Input::target(DWORD pid,const Vec3& position,const World& world,POINT& point){
    auto handle=window(pid);if(!handle||!focus(pid))return false;RECT client{};GetClientRect(handle,&client);
    float x=0,y=0;auto p=position;p.z+=30;
    if(!project(world,p,static_cast<float>(client.right),static_cast<float>(client.bottom),x,y)||y<55||y>client.bottom-170||x<20||x>client.right-20)return false;
    point={static_cast<LONG>(x),static_cast<LONG>(y)};ClientToScreen(handle,&point);return true;
}
bool Input::attack(DWORD pid,const Vec3& position,const World& world,bool select){
    if(!ready_)return false;
    POINT destination{},original{};if(!target(pid,position,world,destination))return false;
    auto hero=bindings_.find("HeroSelect"),attack=bindings_.find("HeroAttack");if(hero==bindings_.end()||attack==bindings_.end())return false;
    GetCursorPos(&original);
    if(select&&!tap(hero->second.key))return false;
    if(!move(destination))return false;Sleep(8);
    if(!focus(pid)){move(original);return false;}
    bool sent=tap(attack->second.key);
    if(sent&&!attack->second.quick){Sleep(8);if(focus(pid))sent=click(MOUSEEVENTF_LEFTDOWN);else sent=false;}
    Sleep(10);move(original);return sent;
}
bool Input::stop(DWORD pid){auto binding=bindings_.find("HeroStop");return ready_&&focus(pid)&&binding!=bindings_.end()&&tap(binding->second.key);}
bool Input::cast_instant(DWORD pid,const std::string& action,bool select){
    if(!ready_||!focus(pid))return false;
    bool no_target=false;auto name=action_binding_name(action,no_target);
    if(name.empty())return false;auto binding=bindings_.find(name);if(binding==bindings_.end()||!binding->second.key)return false;
    if(select){auto hero=bindings_.find("HeroSelect");if(hero==bindings_.end()||!tap(hero->second.key))return false;Sleep(12);}
    return focus(pid)&&tap(binding->second.key);
}
bool Input::cast(DWORD pid,const Vec3& position,const World& world,const std::string& action,bool select){
    if(!ready_)return false;
    bool no_target=false;auto name=action_binding_name(action,no_target);
    if(name.empty())return false;auto binding=bindings_.find(name);if(binding==bindings_.end()||!binding->second.key)return false;
    POINT destination{},original{};if(!target(pid,position,world,destination))return false;GetCursorPos(&original);
    if(select){auto hero=bindings_.find("HeroSelect");if(hero==bindings_.end()||!tap(hero->second.key)){move(original);return false;}}
    if(!move(destination))return false;Sleep(18);
    bool sent=focus(pid)&&tap(binding->second.key);
    if(sent&&!binding->second.quick&&!no_target){Sleep(22);if(focus(pid))sent=click(MOUSEEVENTF_LEFTDOWN);else sent=false;}
    Sleep(25);move(original);return sent;
}
bool cursor_in_ui_zone(float x,float y,float width,float height){
    if(width<=0||height<=0)return true;
    if(x<width*.02f||x>width*.74f)return true; // right-side shop & side edges
    if(y<height*.065f||y>height*.77f)return true; // top bar & bottom HUD/minimap/quickbuy
    return false;
}
float physical_damage(float damage,float armor){return damage*(1-(.06f*armor)/(1+.06f*std::abs(armor)));}
float magical_damage(float damage,float magic_resist){
    float frac=std::abs(magic_resist)<=1.0f?magic_resist:magic_resist*.01f;
    return std::max(0.0f,damage*std::clamp(1.0f-frac,0.0f,2.0f));
}
bool unit_has_state(uint64_t unit_state,int bit){return bit>=0&&bit<64&&((unit_state>>bit)&1ULL)!=0;}
bool is_unit_target_spell(const std::string& name){
    static constexpr const char* kUnitTarget[]{
        "lion_finger_of_death","lion_voodoo","lion_impale","lion_mana_drain",
        "lina_laguna_blade","bane_fiends_grip","bane_nightmare","bane_brain_sap","bane_enfeeble",
        "doom_bringer_doom","shadow_shaman_voodoo","shadow_shaman_shackles","shadow_shaman_ether_shock",
        "necrolyte_reapers_scythe","sniper_assassinate","antimage_mana_void",
        "beastmaster_primal_roar","legion_commander_duel","batrider_flaming_lasso",
        "rubick_telekinesis","rubick_fade_bolt","skywrath_mage_ancient_seal","skywrath_mage_arcane_bolt",
        "vengefulspirit_magic_missile","vengefulspirit_nether_swap","sven_storm_bolt",
        "chaos_knight_chaos_bolt","chaos_knight_reality_rift","ogre_magi_fireblast","ogre_magi_unrefined_fireblast",
        "tinker_laser","zuus_lightning_bolt","pudge_dismember","bloodseeker_rupture",
        "grimstroke_soul_chain","winter_wyvern_winters_curse","lich_chain_frost","lich_frost_nova",
        "luna_lucent_beam","spirit_breaker_nether_strike","terrorblade_sunder","viper_viper_strike",
        "shadow_demon_disruption","shadow_demon_demonic_purge","dragon_knight_dragon_tail",
        "wraith_king_hellfire_blast","skeleton_king_hellfire_blast","phantom_assassin_stifling_dagger",
        "queenofpain_shadow_strike","morphling_adaptive_strike_agi","morphling_adaptive_strike_str",
        "bounty_hunter_shuriken_toss","bounty_hunter_track","slardar_amplify_damage",
        "huskar_life_break","tusk_walrus_punch","oracle_fortunes_end","pugna_decrepify","pugna_life_drain"
    };
    for(const char* s:kUnitTarget)if(name==s)return true;
    return false;
}
bool is_dangerous_aoe_spell(const std::string& name){
    static constexpr const char* kDangerousAoE[]{
        "magnataur_reverse_polarity","enigma_black_hole","tidehunter_ravage",
        "earthshaker_fissure","earthshaker_enchant_totem","earthshaker_echo_slam",
        "centaur_hoof_stomp","slardar_slithereen_crush","axe_berserkers_call",
        "sandking_burrowstrike","lina_light_strike_array","leshrac_split_earth",
        "kunkka_torrent","kunkka_ghostship","invoker_sun_strike","invoker_deafening_blast",
        "faceless_void_chronosphere","mars_arena_of_blood","queenofpain_sonic_wave",
        "zuus_thundergods_wrath","crystal_maiden_freezing_field","obsidian_destroyer_sanity_eclipse",
        "disruptor_static_storm","dark_seer_vacuum","puck_dream_coil","treant_overgrowth",
        "phoenix_supernova","elder_titan_earth_splitter","jakiro_ice_path","nyx_assassin_impale"
    };
    for(const char* s:kDangerousAoE)if(name==s)return true;
    return false;
}
bool enemy_facing_target(const Unit& enemy,const Unit& target,float max_angle_deg){
    float dx=target.position.x-enemy.position.x,dy=target.position.y-enemy.position.y;
    if(dx*dx+dy*dy<16.0f)return true;
    float wanted=std::atan2(dy,dx)*57.2957795f;
    float diff=std::fmod(std::abs(wanted-enemy.facing_yaw),360.0f);
    if(diff>180.0f)diff=360.0f-diff;
    return diff<=max_angle_deg;
}
KillPlan evaluate_kill_steal(const Unit& local,const Unit& enemy){
    KillPlan best;
    if(!local.alive||local.dormant||!enemy.alive||enemy.dormant||enemy.health<=0)return best;
    if(enemy.bkb||unit_has_state(enemy.unit_state,8)||unit_has_state(enemy.unit_state,9))return best;
    float gap=distance(local.position,enemy.position);
    auto consider=[&](int slot,const std::string& name,float raw_damage,float range,bool no_target){
        float eff=magical_damage(raw_damage,enemy.magic_resist);
        if(eff<=0)return;
        float deficit=static_cast<float>(enemy.health)-eff;
        bool in_range=gap<=range;
        bool lethal=deficit<=0;
        if(!best.valid||(lethal&&in_range&&!(best.lethal&&best.in_range))||((lethal==best.lethal)&&(deficit<best.deficit))){
            best={true,lethal,in_range,no_target,slot,name,eff,std::max(0.0f,deficit),range};
        }
    };
    for(const auto& item:local.items){
        if(item.slot<0||item.slot>5||item.cooldown>.05f)continue;
        if(item.mana_cost>0&&local.mana+.5f<static_cast<float>(item.mana_cost))continue;
        if(item.name=="item_dagon")consider(item.slot,item.name,400,700,false);
        else if(item.name=="item_dagon_2")consider(item.slot,item.name,500,750,false);
        else if(item.name=="item_dagon_3")consider(item.slot,item.name,600,800,false);
        else if(item.name=="item_dagon_4")consider(item.slot,item.name,700,850,false);
        else if(item.name=="item_dagon_5")consider(item.slot,item.name,800,900,false);
        else if(item.name=="item_shivas_guard")consider(item.slot,item.name,200,900,true);
    }
    return best;
}
SaveAction choose_auto_save_action(const World& world,const Config& config){
    SaveAction none;
    const Unit* local=nullptr;
    for(const auto& u:world.units)if(u.index==world.local_index){local=&u;break;}
    if(!local||!local->alive||local->dormant||local->channeling||local->max_health<=0)return none;
    // Cannot use items when stunned (5), hexed (6), muted (4), or invulnerable (8)
    if(unit_has_state(local->unit_state,5)||unit_has_state(local->unit_state,6)||unit_has_state(local->unit_state,4)||unit_has_state(local->unit_state,8))return none;
    auto find_ready=[&](const char* want,int min_charges=0)->int{
        for(const auto& item:local->items){
            if(item.slot<0||item.slot>5||item.name!=want||item.cooldown>.05f)continue;
            if(min_charges>0&&item.charges<min_charges)continue;
            if(item.mana_cost>0&&local->mana+.5f<static_cast<float>(item.mana_cost))continue;
            return item.slot;
        }
        return -1;
    };
    // 1. Reflect incoming UNIT-TARGET spell with Lotus Orb ONLY (never on right-clicks or AoE!)
    std::string incoming_unit_spell,incoming_aoe_spell;
    bool enemy_casting_any_spell=false;
    bool phys_attacker_nearby=false;
    bool enemy_in_my_attack_range=false;
    bool threat_nearby=false;
    for(const auto& u:world.units){
        if(u.team==local->team||!u.alive||u.dormant||u.illusion||u.secondary)continue;
        float d=distance(local->position,u.position);
        if((u.hero||u.tower)&&d<=1150.0f)threat_nearby=true;
        if(!u.hero)continue;
        if(d<=std::max(180.0f,local->attack_range)+180.0f)enemy_in_my_attack_range=true;
        float enemy_reach=std::max(180.0f,u.attack_range)+180.0f;
        if(d<=enemy_reach&&u.casting_ability.empty())phys_attacker_nearby=true;
        if(!u.casting_ability.empty()){
            if(d<=1350.0f)enemy_casting_any_spell=true;
            if(d<=1350.0f&&is_unit_target_spell(u.casting_ability)&&enemy_facing_target(u,*local,65.0f)&&incoming_unit_spell.empty()){
                incoming_unit_spell=u.casting_ability;
            }else if(d<=850.0f&&is_dangerous_aoe_spell(u.casting_ability)&&incoming_aoe_spell.empty()){
                incoming_aoe_spell=u.casting_ability;
            }
        }
    }
    // Also detect real flying non-attack tracking spell projectiles aimed directly at local hero!
    if(incoming_unit_spell.empty()){
        for(const auto& pr:world.projectiles){
            if(pr.linear||pr.is_attack||pr.target_index!=local->index)continue;
            if(pr.team!=0&&pr.team==local->team)continue;
            if(distance(pr.position,local->position)<=1050.0f){
                incoming_unit_spell=pr.name.empty()?"enemy_spell_projectile":pr.name;
                enemy_casting_any_spell=true;
                threat_nearby=true;
                break;
            }
        }
    }
    if(local->assassinated&&incoming_unit_spell.empty()){
        incoming_unit_spell="sniper_assassinate";
        enemy_casting_any_spell=true;
        threat_nearby=true;
    }
    if(config.auto_save_reflect&&!incoming_unit_spell.empty()){
        int slot=find_ready("item_lotus_orb");
        if(slot>=0)return {slot,"item_lotus_orb","reflect "+incoming_unit_spell,true};
    }
    // 2. Dodge dangerous incoming spell (BKB / Manta / Eul's / Glimmer — separate opt-in toggle!)
    if(config.auto_save_bkb&&(!incoming_unit_spell.empty()||!incoming_aoe_spell.empty())){
        const auto& threat_spell=!incoming_unit_spell.empty()?incoming_unit_spell:incoming_aoe_spell;
        if(!local->bkb&&!unit_has_state(local->unit_state,9)){
            int slot=find_ready("item_black_king_bar");
            if(slot>=0)return {slot,"item_black_king_bar","bkb vs "+threat_spell,false};
        }
        int slot=find_ready("item_manta");
        if(slot>=0)return {slot,"item_manta","dodge "+threat_spell,false};
        slot=find_ready("item_cyclone");
        if(slot>=0)return {slot,"item_cyclone","eul vs "+threat_spell,true};
        if(!local->true_sight){
            slot=find_ready("item_glimmer_cape");
            if(slot>=0)return {slot,"item_glimmer_cape","glimmer vs "+threat_spell,true};
        }
    }
    // 3. Dispel active basic-dispellable debuff (Silence / Root / Disarm / Orchid / Dust / Vessel)
    if(config.auto_save_dispel&&threat_nearby){
        bool has_debuff=unit_has_state(local->unit_state,3)||unit_has_state(local->unit_state,0)||unit_has_state(local->unit_state,1);
        if(!has_debuff){
            for(const auto& m:local->modifiers){
                if(m.find("Orchid")!=std::string::npos||m.find("Bloodthorn")!=std::string::npos||
                   m.find("Spirit_Vessel")!=std::string::npos||m.find("Dust")!=std::string::npos||
                   m.find("Silence")!=std::string::npos||m.find("Root")!=std::string::npos){has_debuff=true;break;}
            }
        }
        if(has_debuff){
            int slot=find_ready("item_manta");
            if(slot>=0)return {slot,"item_manta","dispel debuff",false};
            slot=find_ready("item_disperser");
            if(slot>=0)return {slot,"item_disperser","dispel debuff",true};
            slot=find_ready("item_guardian_greaves");
            if(slot>=0)return {slot,"item_guardian_greaves","dispel debuff",false};
            slot=find_ready("item_lotus_orb");
            if(slot>=0)return {slot,"item_lotus_orb","dispel debuff",true};
        }
    }
    float hp_pct=100.0f*static_cast<float>(local->health)/static_cast<float>(local->max_health);
    if(hp_pct>config.auto_save_hp_pct||!threat_nearby)return none;
    // 4. Instant heal at low HP (Faerie Fire / Wand >= 3 / Cheese / Greaves / Mek / Satanic)
    if(config.auto_save_heal){
        if(int s=find_ready("item_faerie_fire");s>=0)return {s,"item_faerie_fire","low hp heal",false};
        if(int s=find_ready("item_magic_wand",3);s>=0)return {s,"item_magic_wand","low hp wand",false};
        if(int s=find_ready("item_magic_stick",3);s>=0)return {s,"item_magic_stick","low hp stick",false};
        if(int s=find_ready("item_holy_locket",3);s>=0)return {s,"item_holy_locket","low hp locket",false};
        if(int s=find_ready("item_cheese");s>=0)return {s,"item_cheese","low hp cheese",false};
        if(int s=find_ready("item_guardian_greaves");s>=0)return {s,"item_guardian_greaves","low hp greaves",false};
        if(int s=find_ready("item_mekansm");s>=0)return {s,"item_mekansm","low hp mek",false};
        if(enemy_in_my_attack_range&&!unit_has_state(local->unit_state,1)){
            if(int s=find_ready("item_satanic");s>=0)return {s,"item_satanic","low hp satanic",false};
        }
    }
    // 5. Anti-physical survival when actually being right-clicked (Ghost Scepter / Crimson / Blade Mail)
    if(config.auto_save_phys&&phys_attacker_nearby){
        if(!enemy_casting_any_spell){
            if(int s=find_ready("item_ghost");s>=0)return {s,"item_ghost","phys immunity",false};
        }
        if(int s=find_ready("item_crimson_guard");s>=0)return {s,"item_crimson_guard","phys block",false};
        if(int s=find_ready("item_blade_mail");s>=0)return {s,"item_blade_mail","return phys dmg",false};
    }
    return none;
}
int choose_auto_save_slot(const World& world,const Config& config){return choose_auto_save_action(world,config).slot;}
bool local_visible_to_enemy(const World& world,bool& via_truesight){
    via_truesight=false;
    const Unit* local=nullptr;
    for(const auto& u:world.units)if(u.index==world.local_index){local=&u;break;}
    if(!local||!local->alive||local->dormant)return false;
    if(local->true_sight){via_truesight=true;return true;}
    for(const auto& u:world.units){
        if(u.team==local->team||u.team==4||!u.alive||u.dormant)continue;
        float vision=u.vision_range>100?u.vision_range:(u.hero?1800.0f:u.ward?(u.name.find("sentry")!=std::string::npos?1050.0f:1600.0f):u.tower?850.0f:800.0f);
        if(distance(local->position,u.position)<=vision){
            if(u.ward&&u.name.find("sentry")!=std::string::npos)via_truesight=true;
            return true;
        }
    }
    return false;
}
std::string combo_sequence(const Config& config,const std::string& hero){auto found=config.combo_profiles.find(hero);return found==config.combo_profiles.end()?std::string():found->second;}
bool combo_step_ready(const Unit& local,const std::string& action){
    std::string step=action;if(!step.empty()&&step.back()=='!')step.pop_back();
    if(step.starts_with("item")&&step.size()==5&&step[4]>='1'&&step[4]<='6'){
        int slot=step[4]-'1';
        for(const auto& item:local.items)if(item.slot==slot){
            if(item.cooldown>.05f)return false;
            if(item.mana_cost>0&&local.mana+.5f<static_cast<float>(item.mana_cost))return false;
            return true;
        }
        return false;
    }
    return !step.empty();
}
const Unit* choose_farm_target(const World& world,const Config& config,float width,float height){
    const Unit* local=nullptr;for(const auto& unit:world.units)if(unit.index==world.local_index){local=&unit;break;}
    if(!local||!local->alive||local->channeling||local->dormant)return nullptr;
    const Unit* best=nullptr;float score_best=1e9f;
    for(const auto& unit:world.units){
        if(!unit.creep||unit.roshan||!unit.alive||unit.dormant||unit.index==world.local_index)continue;
        float range=distance(local->position,unit.position);if(range>config.farm_radius)continue;
        bool ally=unit.team==local->team;
        if(ally&&(!config.deny||unit.health*2>unit.max_health))continue;
        if(unit.neutral&&!config.neutrals)continue;
        if(width>0&&height>0){auto position=unit.position;position.z+=30;float x=0,y=0;if(!project(world,position,width,height,x,y)||y<55||y>height-170||x<20||x>width-20)continue;}
        auto forecast=forecast_hit(*local,unit,config);
        if(!forecast.valid)continue;
        bool lethal=forecast.lethal;
        if((config.last_hit||ally)&&!lethal)continue;
        float score=(lethal?-100000.0f:0)+forecast.health+forecast.impact*30+range*.12f+(ally?1000.0f:0);
        if(score<score_best){best=&unit;score_best=score;}
    }
    return best;
}
Runtime::Runtime(){
    wchar_t executable[32768]{};GetModuleFileNameW(nullptr,executable,32768);
    combat_.load(std::filesystem::path(executable).parent_path()/"assets/data/heroes.json");
    worker_=std::thread([this]{run();});
}
Runtime::~Runtime(){stop_=true;if(worker_.joinable())worker_.join();}
World Runtime::snapshot()const{std::lock_guard lock(mutex_);return world_;}
World Runtime::snapshot_live()const{
    World copy;
    {std::lock_guard lock(mutex_);copy=world_;}
    if(copy.ready){
        std::lock_guard flock(fast_mutex_);
        fast_.sync(copy);
    }
    return copy;
}
bool Runtime::live_meta(DWORD& pid,int& local_index,bool& overlay_enabled)const{
    std::lock_guard lock(mutex_);
    pid=world_.pid;local_index=world_.local_index;overlay_enabled=config_.overlay;
    return world_.ready;
}
Status Runtime::status()const{std::lock_guard lock(mutex_);return status_;}
Config Runtime::config()const{std::lock_guard lock(mutex_);return config_;}
void Runtime::configure(const Config& config){std::lock_guard lock(mutex_);config_=config;}
void Runtime::push_alert(const Alert& alert){
    auto now=std::chrono::steady_clock::now();
    for(auto& item:alert_feed_){
        if(item.alert.id==alert.id){
            item.alert.title=alert.title;
            item.alert.subtitle=alert.subtitle;
            item.alert.duration=alert.duration;
            item.created=now;
            return;
        }
    }
    alert_feed_.push_back({alert,now});
    if(alert_feed_.size()>6)alert_feed_.erase(alert_feed_.begin());
}
void Runtime::update_events(World& world,const Config& cfg){
    auto now=std::chrono::steady_clock::now();
    auto clean_name=[](std::string s){
        for(const char* pref:{"npc_dota_hero_","item_"})if(s.starts_with(pref))s.erase(0,std::strlen(pref));
        bool up=true;
        for(char& ch:s){if(ch=='_'){ch=' ';up=true;}else if(up){ch=static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));up=false;}}
        return s;
    };
    // 1. Maintain persistent fade cache with SPATIAL DEDUP (prevents duplicate overlapping circles for Shrapnel/Torrent/etc.!)
    if(cfg.maphack_particles){
        for(const auto& ev:world.fog_events){
            int bx=static_cast<int>(std::floor(ev.position.x/360.0f));
            int by=static_cast<int>(std::floor(ev.position.y/360.0f));
            uint64_t key=((static_cast<uint64_t>(std::hash<std::string>{}(ev.kind+"|"+ev.hero+"|"+ev.label))&0xffffffffULL)<<24)|
                (static_cast<uint64_t>(bx&0xfff)<<12)|static_cast<uint64_t>(by&0xfff);
            auto it=fog_cache_.find(key);
            if(it==fog_cache_.end()){
                fog_cache_.emplace(key,TrackedFog{ev,now,now});
                // Emit high-value Fog/TP/Roshan/Smoke alerts
                if(cfg.alert_feed){
                    std::string zone=map_zone_name(ev.position,true);
                    if(ev.kind=="smoke"){
                        push_alert({"smoke_"+zone,"fog","SMOKE OF DECEIT!",zone,ev.hero,"items","smoke_of_deceit",0,5.0f});
                    }else if(ev.kind=="roshan"){
                        push_alert({"roshan_alert","roshan","ROSHAN!",zone,ev.hero,"items","aegis",0,5.0f});
                    }else if(ev.kind=="blink"&&ev.in_fog){
                        push_alert({"blink_"+ev.hero+"_"+zone,"fog","Blink • "+zone,ev.hero.empty()?"В тумане":clean_name(ev.hero),ev.hero,"items","blink",0,3.5f});
                    }else if((ev.kind=="spell"||ev.kind=="fog_cast")&&ev.in_fog){
                        push_alert({"fog_"+ev.label+"_"+zone,"fog",ev.label+" • "+zone,ev.hero.empty()?"Каст в тумане":clean_name(ev.hero)+" (туман)",ev.hero,ev.icon_kind,ev.icon_name,0,3.8f});
                    }
                }
            }else{
                it->second.ev.position=ev.position;
                if(ev.radius>it->second.ev.radius)it->second.ev.radius=ev.radius;
                if(ev.has_target){it->second.ev.target=ev.target;it->second.ev.has_target=true;}
                if(it->second.ev.hero.empty()&&!ev.hero.empty())it->second.ev.hero=ev.hero;
                it->second.ev.in_fog=it->second.ev.in_fog||ev.in_fog;
                it->second.last_seen=now;
            }
        }
        world.fog_events.clear();
        for(auto it=fog_cache_.begin();it!=fog_cache_.end();){
            float since_last=std::chrono::duration<float>(now-it->second.last_seen).count();
            float total_age=std::chrono::duration<float>(now-it->second.first_seen).count();
            if(since_last>it->second.ev.ttl||total_age>12.0f){it=fog_cache_.erase(it);continue;}
            auto copy=it->second.ev;
            copy.age=since_last;
            world.fog_events.push_back(std::move(copy));
            ++it;
        }
    }else{
        fog_cache_.clear();
        world.fog_events.clear();
    }
    // 2. Emit Enemy Cast & Teleport toast alerts
    if(cfg.alert_feed){
        const Unit* local=nullptr;
        for(const auto& u:world.units)if(u.index==world.local_index){local=&u;break;}
        if(local&&local->alive){
            if(local->assassinated)push_alert({"debuff_assassinate","cast","ASSASSINATE -> ТЫ!","Ультимейт Sniper в тебя!","sniper","abilities","sniper_assassinate",0,2.8f});
            if(local->charged)push_alert({"debuff_charge","cast","CHARGE -> ТЫ!","Spirit Breaker летит в тебя!","spirit_breaker","abilities","spirit_breaker_charge_of_darkness",0,3.5f});
        }
        for(const auto& u:world.units){
            if(!overlay_hero(u)||u.team==world.local_team||u.casting_ability.empty())continue;
            std::string hshort=u.name.starts_with("npc_dota_hero_")?u.name.substr(14):u.name;
            bool aimed_at_me=local&&is_unit_target_spell(u.casting_ability)&&enemy_facing_target(u,*local,60.0f);
            std::string sub=clean_name(u.name)+(aimed_at_me?"  ->  ТЫ!":"  •  кастует");
            push_alert({"cast_"+std::to_string(u.index)+"_"+u.casting_ability,"cast",clean_name(u.casting_ability),sub,hshort,"abilities",u.casting_ability,0,2.6f});
        }
        for(const auto& tp:world.teleports){
            if(tp.team==world.local_team)continue;
            std::string zone=map_zone_name(tp.end,true);
            std::string hshort=tp.hero_name.starts_with("npc_dota_hero_")?tp.hero_name.substr(14):tp.hero_name;
            std::string who=hshort.empty()?(tp.outpost?"Враг (Аванпост)":"Враг"):clean_name(hshort);
            std::string key="tp_"+(hshort.empty()?zone:hshort)+"_"+zone;
            push_alert({key,"tp","TP  ->  "+zone,who+(tp.outpost?" • Аванпост":""),hshort,"items","tpscroll",0,3.8f});
        }
        for(const auto& t:world.thinkers){
            if(t.team==world.local_team)continue;
            std::string zone=map_zone_name(t.position,true);
            push_alert({"think_"+t.name+"_"+zone,"cast",t.name+"!","Опасная AoE-зона • "+zone,"","items","sphere",0,2.8f});
        }
        world.alerts.clear();
        for(auto it=alert_feed_.begin();it!=alert_feed_.end();){
            float el=std::chrono::duration<float>(now-it->created).count();
            if(el>it->alert.duration){it=alert_feed_.erase(it);continue;}
            auto a=it->alert;a.elapsed=el;
            world.alerts.push_back(std::move(a));
            ++it;
        }
    }else{
        alert_feed_.clear();
        world.alerts.clear();
    }
}
void Runtime::run(){
    Reader reader;bool attached=false;
    const auto origin=std::chrono::steady_clock::now();
    while(!stop_){
        if(!attached||!reader.alive()){
            {std::lock_guard flock(fast_mutex_);fast_={};attached=reader.attach();if(attached)fast_=reader.fast_reader();}
            if(!attached){auto cfg=config();fog_cache_.clear();alert_feed_.clear();{std::lock_guard lock(mutex_);world_={};world_.error=reader.error();status_.key_bindings_loaded=false;status_.farm_state=cfg.farm?FarmState::WaitingClient:FarmState::Off;}for(int i=0;i<20&&!stop_;i++)Sleep(100);continue;}
            bool loaded=input_.load_bindings();{std::lock_guard lock(mutex_);status_.key_bindings_loaded=loaded;if(!loaded)status_.last_action=input_.error();}
        }
        auto cfg=config();
        bool cam_ok=reader.apply_camera(cfg.camera_enabled,cfg.camera_distance,cfg.camera_disable_fog,cfg.camera_override_farz,cfg.camera_pitch);
        auto world=reader.poll();
        combat_.update(world,std::chrono::duration<float>(std::chrono::steady_clock::now()-origin).count());
        update_events(world,cfg);
        bool via_ts=false;
        bool visible=cfg.visible_by_enemy&&local_visible_to_enemy(world,via_ts);
        {std::lock_guard lock(mutex_);status_.visible_to_enemy=visible;status_.visible_via_truesight=via_ts;status_.camera_active=cfg.camera_enabled&&cam_ok;}
        automate(world,cfg);
        {std::lock_guard lock(mutex_);world_=std::move(world);last_poll_=std::chrono::steady_clock::now();}
        Sleep(16);
    }
    std::lock_guard flock(fast_mutex_);fast_={};
}
void Runtime::farm(const World& world,const Config& cfg){
    auto state=[&](FarmState value){std::lock_guard lock(mutex_);status_.farm_state=value;};
    {std::lock_guard lock(mutex_);status_.nearby_creeps=status_.onscreen_creeps=0;status_.observed_target=-1;status_.observed_health=status_.predicted_health=status_.hit_damage=status_.one_hit_threshold=status_.impact_ms=0;}
    bool farm_active=cfg.farm_hold_mode?((GetAsyncKeyState(cfg.farm_key)&0x8000)!=0):cfg.farm;
    if(!farm_active){stop_after_hit_=false;held_=false;state(FarmState::Off);return;}
    if(!world.ready){state(FarmState::WaitingClient);return;}
    const Unit* local=nullptr;for(const auto& unit:world.units)if(unit.index==world.local_index)local=&unit;
    if(!local){state(FarmState::MissingHero);return;}
    if(!local->alive||local->dormant){state(FarmState::Dead);return;}
    if(!world.matrix_valid){state(FarmState::MissingProjection);return;}
    if(!status().key_bindings_loaded){state(FarmState::MissingBindings);return;}
    DWORD foreground=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
    if(foreground!=world.pid){stop_after_hit_=false;state(FarmState::InactiveGame);return;}
    if(local->channeling||unit_has_state(local->unit_state,5)||unit_has_state(local->unit_state,6)||unit_has_state(local->unit_state,1)){state(FarmState::Channeling);return;}
    auto now=std::chrono::steady_clock::now();
    RECT viewport{};auto window=input_.window(world.pid);if(!window||!GetClientRect(window,&viewport)){state(FarmState::InactiveGame);return;}
    auto width=static_cast<float>(viewport.right),height=static_cast<float>(viewport.bottom);
    // Shop / HUD / manual mouse guard: never hijack the user's cursor while shopping or moving!
    if(cfg.farm_shop_guard){
        POINT cur{};GetCursorPos(&cur);
        if(has_mouse_pos_&&now-last_script_mouse_>std::chrono::milliseconds(110)){
            if(std::abs(cur.x-last_mouse_pos_.x)+std::abs(cur.y-last_mouse_pos_.y)>=10)last_mouse_move_=now;
        }
        last_mouse_pos_=cur;has_mouse_pos_=true;
        POINT client_pt=cur;ScreenToClient(window,&client_pt);
        bool mouse_buttons=((GetAsyncKeyState(VK_LBUTTON)|GetAsyncKeyState(VK_RBUTTON))&0x8000)!=0;
        bool moving=cfg.farm_mouse_pause_ms>0&&now-last_mouse_move_<std::chrono::milliseconds(static_cast<int>(cfg.farm_mouse_pause_ms));
        if(mouse_buttons||moving||cursor_in_ui_zone(static_cast<float>(client_pt.x),static_cast<float>(client_pt.y),width,height)){
            stop_after_hit_=false;state(FarmState::UserBusy);return;
        }
    }
    if(stop_after_hit_&&now>=attack_pending_){input_.stop(world.pid);stop_after_hit_=false;}
    if(now<attack_pending_||now-last_command_<std::chrono::milliseconds(160)){state(FarmState::PendingHit);return;}
    if(local->attack_clock_known&&local->attack_elapsed<local->attack_point+.05f){state(FarmState::Windup);return;}
    int nearby=0,onscreen=0;const Unit* observed=nullptr;HitForecast seen;float best=1e9f;
    for(const auto& unit:world.units){
        if(!unit.creep||unit.roshan||!unit.alive||unit.dormant||distance(local->position,unit.position)>cfg.farm_radius)continue;
        if(unit.team==local->team&&(!cfg.deny||unit.health*2>unit.max_health))continue;
        if(unit.neutral&&!cfg.neutrals)continue;
        nearby++;auto position=unit.position;position.z+=30;float x=0,y=0;
        if(!project(world,position,width,height,x,y)||y<55||y>height-170||x<20||x>width-20)continue;
        onscreen++;auto forecast=forecast_hit(*local,unit,cfg);
        float score=std::abs(unit.health-forecast.threshold)+(forecast.valid?0:10000);
        if(score<best){best=score;observed=&unit;seen=forecast;}
    }
    {std::lock_guard lock(mutex_);status_.nearby_creeps=nearby;status_.onscreen_creeps=onscreen;
        if(observed){status_.observed_target=observed->index;status_.observed_health=static_cast<float>(observed->health);status_.predicted_health=seen.health;status_.hit_damage=seen.damage;status_.one_hit_threshold=std::floor(seen.threshold);status_.impact_ms=seen.impact*1000;}}
    if(!nearby){state(FarmState::NoCreeps);return;}
    if(!onscreen){state(FarmState::Offscreen);return;}
    auto* target=choose_farm_target(world,cfg,width,height);
    if(!target){state(FarmState::WaitingHealth);return;}
    // Reselect for every order: manual clicks or quick attack can change selection.
    if(!input_.attack(world.pid,target->position,world,true)){state(FarmState::InputRejected);return;}
    last_script_mouse_=std::chrono::steady_clock::now();
    GetCursorPos(&last_mouse_pos_);has_mouse_pos_=true;
    last_command_=now;previous_target_=target->index;held_=true;
    auto forecast=forecast_hit(*local,*target,cfg);
    attack_pending_=now+std::chrono::milliseconds(static_cast<int>((forecast.impact+.12f)*1000));
    stop_after_hit_=cfg.last_hit;
    std::lock_guard lock(mutex_);status_.farm_state=FarmState::Ready;status_.commands++;status_.target=target->index;
    status_.last_action="attack "+target->name+" | HP "+std::to_string(static_cast<int>(forecast.health))+" / hit "+std::to_string(static_cast<int>(forecast.damage))+" | "+std::to_string(static_cast<int>(forecast.impact*1000))+" ms";
}
void Runtime::automate(const World& world,const Config& cfg){
    farm(world,cfg);
    if(!world.ready||!world.matrix_valid)return;
    bool combo=cfg.combo&&(GetAsyncKeyState(cfg.combo_key)&0x8000)!=0;
    if(combo&&!combo_held_){
        DWORD foreground=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
        if(foreground!=world.pid||!status().key_bindings_loaded)return;
        const Unit* local=nullptr;for(const auto& unit:world.units)if(unit.index==world.local_index)local=&unit;
        if(!local||!local->alive||local->dormant||local->channeling)return;
        auto profile=combo_sequence(cfg,local->name);
        if(profile.empty()){combo_held_=true;std::lock_guard lock(mutex_);status_.last_action="combo: no profile for "+local->name;return;}
        auto window=input_.window(world.pid);RECT rect{};if(!window||!GetClientRect(window,&rect))return;
        POINT cursor{};GetCursorPos(&cursor);ScreenToClient(window,&cursor);
        const Unit* target=nullptr;float best=cfg.combo_target_radius;
        for(const auto& unit:world.units)if(overlay_hero(unit)&&unit.team!=local->team){
            float x=0,y=0;if(!project(world,unit.position,static_cast<float>(rect.right),static_cast<float>(rect.bottom),x,y))continue;
            float gap=std::hypot(x-cursor.x,y-cursor.y);if(gap<best){best=gap;target=&unit;}
        }
        std::istringstream sequence(profile);std::string action;bool first=true;
        while(std::getline(sequence,action,',')&&!stop_&&(GetAsyncKeyState(cfg.combo_key)&0x8000)){
            action.erase(std::remove_if(action.begin(),action.end(),[](unsigned char ch){return isspace(ch)!=0;}),action.end());
            if(action.empty()||!combo_step_ready(*local,action))continue;
            bool no_target=action.ends_with('!');
            bool cast_ok=false;
            if(no_target)cast_ok=input_.cast_instant(world.pid,action,first);
            else if(target)cast_ok=input_.cast(world.pid,target->position,world,action,first);
            if(cast_ok){
                first=false;
                {std::lock_guard lock(mutex_);status_.commands++;status_.last_action="cast "+action;}
                for(int elapsed=0;elapsed<static_cast<int>(cfg.combo_delay_ms)&&!stop_&&(GetAsyncKeyState(cfg.combo_key)&0x8000);elapsed+=10)Sleep(10);
            }
        }
    }
    combo_held_=combo;
    auto now=std::chrono::steady_clock::now();
    if(now-last_utility_<std::chrono::milliseconds(250))return;
    DWORD foreground=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
    if(foreground!=world.pid||!status().key_bindings_loaded)return;
    const Unit* local=nullptr;for(const auto& u:world.units)if(u.index==world.local_index){local=&u;break;}
    if(!local||!local->alive||local->dormant||local->channeling)return;
    if(cfg.auto_save){
        auto save=choose_auto_save_action(world,cfg);
        if(save.slot>=0&&save.slot<=5){
            std::string act="item"+std::to_string(save.slot+1)+(save.self_target?"":"!");
            bool sent=save.self_target?input_.cast(world.pid,local->position,world,act,true):input_.cast_instant(world.pid,act,true);
            if(sent){
                last_utility_=now;
                if(save.self_target){last_script_mouse_=std::chrono::steady_clock::now();GetCursorPos(&last_mouse_pos_);has_mouse_pos_=true;}
                std::string iname=save.item_name.starts_with("item_")?save.item_name.substr(5):save.item_name;
                if(cfg.alert_feed)push_alert({"save_"+iname,"save","Auto-Save: "+iname,save.reason,"","items",iname,0,3.2f});
                std::lock_guard lock(mutex_);status_.commands++;status_.last_action="auto-save "+save.item_name+" ("+save.reason+")";
                return;
            }
        }
    }
    if(cfg.kill_steal){
        for(const auto& unit:world.units){
            if(!overlay_hero(unit)||unit.team==local->team)continue;
            auto plan=evaluate_kill_steal(*local,unit);
            if(!plan.valid||!plan.lethal||!plan.in_range||plan.slot<0||plan.slot>5)continue;
            std::string act="item"+std::to_string(plan.slot+1)+(plan.no_target?"!":"");
            bool sent=plan.no_target?input_.cast_instant(world.pid,act,true):input_.cast(world.pid,unit.position,world,act,true);
            if(sent){
                last_utility_=now;
                std::lock_guard lock(mutex_);status_.commands++;status_.last_action="kill-steal "+plan.item_name+" -> "+unit.name;
                break;
            }
        }
    }
}
}
