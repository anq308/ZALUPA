#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include <unordered_map>
#include <array>
#include <optional>
#include <memory>
#include <filesystem>

namespace dx::game {
struct Vec3 {float x=0,y=0,z=0;};
struct Ability {int index=-1,slot=-1,level=0,charges=0,mana_cost=0;std::string name;float cooldown=0,cooldown_max=0,cast_start=0,channel_start=0;bool casting=false,hidden=false;};
struct Teleport {int hero=-1,team=0;std::string hero_name;Vec3 start,end;float duration=0;bool outpost=false,from_particle=false;};
struct Thinker {int index=-1,team=0;std::string name;Vec3 position;float radius=225;};
struct Rune {int index=-1,type=-1;Vec3 position;};
struct FogEvent {
    uint32_t id=0;
    int team=0;
    std::string kind;
    std::string hero;
    std::string label;
    std::string icon_kind;
    std::string icon_name;
    std::string path;
    Vec3 position;
    Vec3 target;
    float radius=0;
    bool has_target=false;
    bool in_fog=false;
    float age=0;
    float ttl=4.5f;
};
struct Projectile {
    int id=0;
    bool linear=false;
    bool is_attack=false;
    int source_index=-1;
    int target_index=-1;
    int team=0;
    std::string hero;
    std::string name;
    Vec3 start;
    Vec3 position;
    Vec3 end;
    Vec3 velocity;
    float max_distance=0;
};
struct Alert {
    std::string id;
    std::string category;
    std::string title;
    std::string subtitle;
    std::string hero;
    std::string icon_kind;
    std::string icon_name;
    float elapsed=0;
    float duration=3.5f;
};
struct Unit {
    uint32_t handle=0;
    uintptr_t node_address=0;
    int index=-1,team=0,health=0,max_health=0,level=0,player=-1,healthbar_offset=0;
    std::string name;
    Vec3 position;
    float facing_yaw=0;
    float mana=0,max_mana=0,armor=0,magic_resist=25,damage_min=0,damage_max=0,attack_range=0,last_attack=0,simulation_time=0;
    float attack_point=.3f,base_attack_time=1.7f,attack_speed=100,attack_period=1.7f;
    float projectile_speed=0,move_speed=300,hull=24,health_rate=0;
    float creep_bonus=0;
    float attack_elapsed=0,health_regen=0,vision_range=0;
    uint64_t unit_state=0;
    bool attack_clock_known=false;
    bool ranged=false,health_trend=false,secondary=false;
    bool hero=false,creep=false,neutral=false,ward=false,tower=false,roshan=false,illusion=false,dormant=false,alive=false,channeling=false;
    bool true_sight=false,smoked=false,bkb=false,assassinated=false,charged=false;
    std::string casting_ability;
    float casting_start=0;
    std::vector<Ability> items,abilities;
    std::vector<std::string> modifiers;
};
struct World {
    DWORD pid=0;
    uint64_t sequence=0;
    bool ready=false,matrix_valid=false;
    bool camera_ready=false,camera_writable=false;
    bool particle_manager_ready=false,projectile_manager_ready=false;
    size_t live_particles=0;
    float camera_distance_live=1200;
    int local_index=-1,local_player=-1,local_team=0;
    int outgoing_orders=0,server_orders=0;
    int game_state=0;
    float game_start_time=0,radiant_glyph_cd=0,dire_glyph_cd=0;
    int roshan_phase=-1;
    float roshan_phase_start=0,roshan_phase_end=0;
    int next_rune_type=-1,next_rune_side=-1;
    std::string error;
    std::array<float,16> matrix{};
    std::vector<Unit> units;
    std::vector<Teleport> teleports;
    std::vector<Thinker> thinkers;
    std::vector<Rune> runes;
    std::vector<FogEvent> fog_events;
    std::vector<Projectile> projectiles;
    std::vector<Alert> alerts;
    size_t classes=0,identities=0;
};
struct FastFrameReader {
    HANDLE handle=nullptr;
    uintptr_t matrix_address=0;
    uint32_t origin_offset=0;
    bool sync(World& world)const;
};
struct SectionView {std::string name;uintptr_t address=0;std::vector<unsigned char> bytes;};
struct CameraAddresses {
    uintptr_t distance_cvar=0;
    uintptr_t distance_cache=0;
    uintptr_t farz_cvar=0;
    uintptr_t fog_cvar=0;
    uintptr_t pitch_cvar=0;
    bool valid()const{return distance_cvar!=0&&distance_cache!=0;}
};
CameraAddresses resolve_camera_addresses(const std::vector<SectionView>& sections);
CameraAddresses resolve_camera_addresses_from_file(const std::filesystem::path& client_dll);
class Process {
public:
    ~Process();
    bool attach();
    bool alive() const;
    bool writable() const {return writable_;}
    HANDLE native_handle() const {return handle_;}
    bool read(uintptr_t address,void* buffer,size_t size) const;
    bool write(uintptr_t address,const void* buffer,size_t size) const;
    template<class T>T value(uintptr_t address)const {T result{};read(address,&result,sizeof result);return result;}
    template<class T>bool write_value(uintptr_t address,const T& v)const {return write(address,&v,sizeof v);}
    std::string string(uintptr_t address,size_t limit=128) const;
    struct Module {uintptr_t base=0;size_t size=0;};
    Module module(const wchar_t* name) const;
    DWORD pid=0;
private:
    HANDLE handle_=nullptr;
    bool writable_=false;
};
class Reader {
public:
    ~Reader();
    bool attach();
    World poll();
    bool apply_camera(bool enabled,float distance,bool disable_fog,bool override_farz,float pitch);
    void restore_camera();
    bool alive() const {return process_.alive();}
    bool camera_ready() const {return camera_.valid();}
    bool camera_writable() const {return process_.writable();}
    FastFrameReader fast_reader() const;
    const std::string& error()const{return error_;}
private:
    struct Class {uint32_t size=0;std::unordered_map<std::string,uint32_t> fields;};
    bool resolve_class(const std::string& name,const std::vector<SectionView>& sections);
    uint32_t offset(const std::string& type,const std::string& member)const;
    std::optional<uint32_t> try_offset(const std::string& type,const std::string& member)const;
    uintptr_t entity(uint32_t handle)const;
    std::string name(uintptr_t identity,uint32_t handle);
    std::vector<uint32_t> vector_handles(uintptr_t at,int maximum,bool embedded=false)const;
    Ability ability(uint32_t handle,int slot,bool item);
    std::string rtti(uintptr_t instance);
    std::string particle_resource_name(uintptr_t res_ptr);
    bool read_particle_cp(uintptr_t coll,int cp_index,Vec3& out);
    void poll_particles(World& world,const std::unordered_map<int,size_t>& unit_by_index);
    void poll_projectiles(World& world,const std::unordered_map<int,size_t>& unit_by_index);
    Process process_;
    Process::Module client_;
    Process::Module particles_mod_;
    uintptr_t entity_global_=0;
    uintptr_t matrix_address_=0;
    uintptr_t system_=0;
    uintptr_t particle_sys_=0;
    uintptr_t proj_sys_ptr_=0;
    bool proj_sys_realloc_=true;
    uint32_t pm_vec_offset_=0;
    uint32_t cp_max_off_=0x174,cp_idx_off_=0x178,cp_arr_off_=0x180,cp_stride_=0xE0;
    bool cp_layout_probed_=false;
    uint32_t proj_track_off_=0x38,proj_linear_off_=0x2038;
    bool proj_layout_probed_=false;
    CameraAddresses camera_;
    bool camera_orig_saved_=false,camera_applied_=false;
    float orig_distance_=1200,orig_farz_=-1,orig_pitch_=60;
    uint8_t orig_fog_=1;
    uint32_t chunk_offset_=0x10,stride_=0x70;
    uint64_t sequence_=0;
    std::unordered_map<std::string,Class> classes_;
    std::unordered_map<uint32_t,std::string> names_;
    std::unordered_map<uintptr_t,std::string> types_;
    std::unordered_map<uintptr_t,std::string> particle_names_;
    std::vector<unsigned char> chunk_scratch_;
    std::string error_;
};
float distance(const Vec3& a,const Vec3& b);
bool project(const World& world,const Vec3& position,float width,float height,float& x,float& y);
bool project_unclipped(const World& world,const Vec3& position,float width,float height,float& x,float& y);
std::optional<FogEvent> classify_particle(uint32_t id,const std::string& vpcf,const Vec3& cp0,const Vec3& cp1,const std::string& owner_hero,int owner_team,bool owner_dormant,int local_team);
std::string map_zone_name(const Vec3& pos,bool ru);
nlohmann::json to_json(const World& world);
}
