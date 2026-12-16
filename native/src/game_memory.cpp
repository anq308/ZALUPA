#include "game_memory.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <set>
#include <stdexcept>

namespace dx::game {
namespace {
const SectionView* find_section(const std::vector<SectionView>& sections,const char* name){
    for(const auto& s:sections)if(s.name==name)return &s;
    return nullptr;
}
bool in_section(const SectionView* section,uintptr_t address){
    return section&&address>=section->address&&address<section->address+section->bytes.size();
}
bool looks_printable_ident(const std::string& s){
    if(s.size()<3||s.size()>96)return false;
    for(unsigned char ch:s)if(ch<32||ch>126)return false;
    return true;
}
bool is_valid_world_pos(const Vec3& p){
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&
        std::abs(p.x)<20000.0f&&std::abs(p.y)<20000.0f&&std::abs(p.z)<5000.0f&&
        (std::abs(p.x)>25.0f||std::abs(p.y)>25.0f);
}
std::string extract_hero_from_vpcf(const std::string& p){
    auto pos=p.find("hero_");
    if(pos==std::string::npos)return {};
    pos+=5;
    size_t end=pos;
    while(end<p.size()&&(std::isalnum(static_cast<unsigned char>(p[end]))||p[end]=='_'))end++;
    if(end<=pos)return {};
    std::string h=p.substr(pos,end-pos);
    // Normalize Valve particle folder names to hero short names where they differ
    if(h=="windrunner"||h=="sniper"||h=="pudge"||h=="invoker"||h=="lina"||h=="lion"||h=="kunkka"||h=="mirana"||h=="enigma"||h=="magnataur"||h=="zeus"||h=="zuus"||h=="axe"||h=="juggernaut"||h=="antimage"||h=="leshrac"||h=="bloodseeker"||h=="spirit_breaker"||h=="furion"||h=="wisp"||h=="abyssal_underlord"||h=="tinker"||h=="faceless_void"||h=="tidehunter"||h=="sandking"||h=="elder_titan"||h=="ancient_apparition"||h=="earthshaker"||h=="warlock"||h=="queenofpain"||h=="storm_spirit"||h=="ember_spirit"||h=="void_spirit"||h=="pugna"||h=="slark"||h=="riki"||h=="bounty_hunter"||h=="nyx_assassin"||h=="clinkz"||h=="weaver"||h=="phantom_assassin"||h=="ursa"||h=="huskar"||h=="troll_warlord"||h=="meepo"||h=="alchemist"||h=="templar_assassin"||h=="shadow_fiend"||h=="nevermore"||h=="necrolyte"||h=="doom_bringer"||h=="legion_commander"||h=="batrider"||h=="beastmaster"||h=="rubick"||h=="disruptor"||h=="skywrath_mage"||h=="monkey_king"||h=="muerta"||h=="primal_beast"||h=="marci"||h=="dawnbreaker"||h=="snapfire"||h=="mars"||h=="grimstroke"||h=="dark_willow"||h=="pangolier"||h=="ringmaster"||h=="kez"){}
    if(h=="zeus")h="zuus";
    else if(h=="shadow_fiend")h="nevermore";
    else if(h=="underlord")h="abyssal_underlord";
    else if(h=="sandking")h="sand_king";
    else if(h=="clockwerk")h="rattletrap";
    else if(h=="nature_prophet"||h=="natures_prophet")h="furion";
    else if(h=="outworld_destroyer"||h=="obsidian_destroyer")h="obsidian_destroyer";
    else if(h=="lifestealer")h="life_stealer";
    else if(h=="timbersaw")h="shredder";
    else if(h=="wraith_king")h="skeleton_king";
    else if(h=="centaur")h="centaur";
    else if(h=="treant")h="treant";
    else if(h=="io")h="wisp";
    else if(h=="magnus")h="magnataur";
    else if(h=="necrophos")h="necrolyte";
    else if(h=="doom")h="doom_bringer";
    else if(h=="vengeful")h="vengefulspirit";
    return h;
}
bool particle_is_interesting_path(const std::string& p){
    if(p.empty()||p.size()>220)return false;
    // Block all UI, ambient, weather, neutral camp idle, passive attack/hit/debuff spam
    for(const char* bad:{
        "particles/ui/","particles/ui_mouseactions/","particles/rain_fx/","particles/world_",
        "particles/econ/events/","particles/status_fx/","particles/generic_gameplay/",
        "neutral_fx","neutrals/","creep_","ranged_creep","tower_attack","base_attack",
        "ambient","loadout","_idle","_eyes","footprint","water_ripples","weather",
        "_slow","_debuff","_hit","_impact","_headshot","_crit","_proc","_blood",
        "_muzzle","_tracer","_bullet","_shell","_damage","_burn","_poison","_bleed",
        "_mark","_death","_corpse","_dust","_flare","_spark","_overhead","_cast_glow",
        "_bash","_stun","_shield","_armor","_regen","_heal","_mana","_levelup",
        "_gold","_coin","_xp","_range_finder","_selection","_trail","_buff","_weapon","_glow","_aura","_ring"})
        if(p.find(bad)!=std::string::npos)return false;
    for(const char* good:{
        "teleport","smoke_of_deceit","blink_dagger","roshan_slam","roshan_spawn","aegis",
        "relocate","darkrift","dark_rift","shrapnel","sun_strike","torrent","light_strike",
        "split_earth","invoker_emp","blackhole","black_hole","echo_stomp","earth_splitter",
        "meathook","meat_hook","spell_arrow","assassinate","sniper_crosshair",
        "charge_of_darkness","bloodritual","ice_blast","chronosphere","reverse_polarity",
        "ravage","epicenter","meteor_hammer","rain_of_chaos","tinker_rearm",
        "underlord_pit","static_storm","midnight_pulse","macropyre","freezing_field",
        "ice_vortex","ghostship","fur_army"})
        if(p.find(good)!=std::string::npos)return true;
    if(p.find("particles/units/heroes/hero_")!=std::string::npos)return true;
    return false;
}
std::string clean_ability_label(std::string stem,const std::string& hero){
    if(!hero.empty()&&stem.starts_with(hero+"_"))stem.erase(0,hero.size()+1);
    for(const char* suf:{"_cast","_start","_end","_aoe","_area","_ground","_team","_enemy","_base","_core","_main","_launch","_v2","_fx"})
        if(stem.ends_with(suf))stem.resize(stem.size()-std::strlen(suf));
    bool up=true;
    for(char& ch:stem){if(ch=='_'){ch=' ';up=true;}else if(up){ch=static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));up=false;}}
    return stem;
}
std::string short_hero_name(const std::string& full){
    return full.starts_with("npc_dota_hero_")?full.substr(14):full;
}
uintptr_t resolve_game_system(const Process& process,const std::vector<SectionView>& sections,const char* system_name,bool& is_realloc){
    is_realloc=false;
    const auto* rdata=find_section(sections,".rdata");
    const auto* data=find_section(sections,".data");
    if(!rdata||!data)return 0;
    std::string needle(system_name);needle.push_back('\0');
    auto from=rdata->bytes.begin();
    while(from!=rdata->bytes.end()){
        auto found=std::search(from,rdata->bytes.end(),needle.begin(),needle.end());
        if(found==rdata->bytes.end())break;
        from=found+1;
        uintptr_t str_va=rdata->address+static_cast<size_t>(found-rdata->bytes.begin());
        const auto* pat=reinterpret_cast<const unsigned char*>(&str_va);
        auto cursor=data->bytes.begin();
        while(cursor!=data->bytes.end()){
            auto ref=std::search(cursor,data->bytes.end(),pat,pat+8);
            if(ref==data->bytes.end())break;
            cursor=ref+1;
            if(ref-data->bytes.begin()<0x10)continue;
            uintptr_t fac=data->address+static_cast<size_t>(ref-data->bytes.begin())-0x10;
            uintptr_t vt=process.value<uintptr_t>(fac);
            uintptr_t nxt=process.value<uintptr_t>(fac+8);
            uintptr_t gs=process.value<uintptr_t>(fac+0x18);
            if(vt<0x10000||gs<0x10000)continue;
            if(nxt>0x10000){
                auto nxt_name=process.string(process.value<uintptr_t>(nxt+0x10),64);
                if(!looks_printable_ident(nxt_name))continue;
            }
            uintptr_t vf8=process.value<uintptr_t>(vt+8*8);
            std::array<unsigned char,3> code{};
            if(vf8>0x10000&&process.read(vf8,code.data(),code.size())){
                is_realloc=(code[0]==0xB0&&code[1]==0x01&&code[2]==0xC3);
            }
            return gs;
        }
    }
    return 0;
}
uintptr_t find_cvar_global(const std::vector<SectionView>& sections,const char* cvar_name,std::vector<uintptr_t>* callbacks=nullptr){
    const auto* rdata=find_section(sections,".rdata");
    const auto* text=find_section(sections,".text");
    const auto* data=find_section(sections,".data");
    if(!rdata||!text||!data)return 0;
    std::string needle(cvar_name);needle.push_back('\0');
    auto str_it=std::search(rdata->bytes.begin(),rdata->bytes.end(),needle.begin(),needle.end());
    if(str_it==rdata->bytes.end())return 0;
    uintptr_t str_va=rdata->address+static_cast<size_t>(str_it-rdata->bytes.begin());
    const auto* code=text->bytes.data();
    const size_t n=text->bytes.size();
    for(size_t i=0;i+7<n;i++){
        if(code[i]==0x48&&code[i+1]==0x8D&&code[i+2]==0x15){
            int32_t disp=0;std::memcpy(&disp,code+i+3,4);
            if(text->address+i+7+disp!=str_va)continue;
            uintptr_t cvar_addr=0;
            std::vector<uintptr_t> cbs;
            size_t end=std::min(n-7,i+200);
            for(size_t j=i+7;j<end;j++){
                if(j+2<n&&code[j]==0xCC&&code[j+1]==0xCC&&code[j+2]==0xCC)break;
                if(code[j]==0x48&&code[j+1]==0x8D&&code[j+2]==0x05){
                    int32_t d=0;std::memcpy(&d,code+j+3,4);
                    uintptr_t tgt=text->address+j+7+d;
                    if(in_section(text,tgt))cbs.push_back(tgt);
                }
                if(code[j]==0x48&&code[j+1]==0x8D&&code[j+2]==0x0D){
                    int32_t d=0;std::memcpy(&d,code+j+3,4);
                    uintptr_t tgt=text->address+j+7+d;
                    if(in_section(data,tgt)){cvar_addr=tgt;break;}
                }
            }
            if(cvar_addr){
                if(callbacks)*callbacks=std::move(cbs);
                return cvar_addr;
            }
        }
    }
    return 0;
}
}
CameraAddresses resolve_camera_addresses(const std::vector<SectionView>& sections){
    CameraAddresses result;
    const auto* text=find_section(sections,".text");
    const auto* data=find_section(sections,".data");
    if(!text||!data)return result;
    std::vector<uintptr_t> callbacks;
    result.distance_cvar=find_cvar_global(sections,"dota_camera_distance",&callbacks);
    if(result.distance_cvar){
        const auto* code=text->bytes.data();
        const size_t n=text->bytes.size();
        for(uintptr_t cb:callbacks){
            if(!in_section(text,cb))continue;
            size_t start=static_cast<size_t>(cb-text->address);
            size_t end=std::min(n-8,start+180);
            for(size_t j=start;j<end;j++){
                if(code[j]==0x48&&code[j+1]==0x8D&&code[j+2]==0x0D){
                    int32_t d=0;std::memcpy(&d,code+j+3,4);
                    if(text->address+j+7+d!=result.distance_cvar)continue;
                    size_t store_end=std::min(n-8,j+40);
                    for(size_t k=j+7;k<store_end;k++){
                        if(code[k]==0xF3&&code[k+1]==0x0F&&code[k+2]==0x11&&code[k+3]==0x05){
                            int32_t sd=0;std::memcpy(&sd,code+k+4,4);
                            uintptr_t cache=text->address+k+8+sd;
                            if(in_section(data,cache)){result.distance_cache=cache;break;}
                        }
                    }
                    if(result.distance_cache)break;
                }
            }
            if(result.distance_cache)break;
        }
    }
    result.farz_cvar=find_cvar_global(sections,"r_farz");
    result.fog_cvar=find_cvar_global(sections,"fog_enable");
    result.pitch_cvar=find_cvar_global(sections,"dota_camera_pitch_max");
    return result;
}
CameraAddresses resolve_camera_addresses_from_file(const std::filesystem::path& client_dll){
    std::ifstream file(client_dll,std::ios::binary);
    if(!file)return {};
    IMAGE_DOS_HEADER dos{};file.read(reinterpret_cast<char*>(&dos),sizeof dos);
    if(!file||dos.e_magic!=IMAGE_DOS_SIGNATURE)return {};
    file.seekg(dos.e_lfanew);
    IMAGE_NT_HEADERS64 pe{};file.read(reinterpret_cast<char*>(&pe),sizeof pe);
    if(!file||pe.Signature!=IMAGE_NT_SIGNATURE)return {};
    file.seekg(dos.e_lfanew+24+pe.FileHeader.SizeOfOptionalHeader);
    std::vector<IMAGE_SECTION_HEADER> headers(pe.FileHeader.NumberOfSections);
    file.read(reinterpret_cast<char*>(headers.data()),static_cast<std::streamsize>(headers.size()*sizeof(IMAGE_SECTION_HEADER)));
    if(!file)return {};
    std::vector<SectionView> sections;
    for(const auto& header:headers){
        char title[9]{};std::memcpy(title,header.Name,8);std::string name=title;
        if(name!=".text"&&name!=".rdata"&&name!=".data")continue;
        SectionView section;section.name=name;section.address=header.VirtualAddress;
        size_t size=std::max(header.Misc.VirtualSize,header.SizeOfRawData);
        section.bytes.resize(size);
        if(header.SizeOfRawData>0){
            file.seekg(header.PointerToRawData);
            file.read(reinterpret_cast<char*>(section.bytes.data()),std::min(size,static_cast<size_t>(header.SizeOfRawData)));
        }
        sections.push_back(std::move(section));
    }
    return resolve_camera_addresses(sections);
}
Process::~Process(){if(handle_)CloseHandle(handle_);}
bool Process::attach(){
    if(handle_){CloseHandle(handle_);handle_=nullptr;}pid=0;writable_=false;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot==INVALID_HANDLE_VALUE)return false;
    PROCESSENTRY32W entry{};entry.dwSize=sizeof entry;
    if(Process32FirstW(snapshot,&entry))do{if(_wcsicmp(entry.szExeFile,L"dota2.exe")==0){pid=entry.th32ProcessID;break;}}while(Process32NextW(snapshot,&entry));
    CloseHandle(snapshot);
    if(!pid)return false;
    handle_=OpenProcess(PROCESS_VM_READ|PROCESS_VM_WRITE|PROCESS_VM_OPERATION|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(handle_){writable_=true;return true;}
    handle_=OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    return handle_!=nullptr;
}
bool Process::alive()const{DWORD status=0;return handle_&&GetExitCodeProcess(handle_,&status)&&status==STILL_ACTIVE;}
bool Process::read(uintptr_t address,void* buffer,size_t size)const{
    if(!handle_||address<0x10000||address>0x7fffffffffff||size>256*1024*1024)return false;
    SIZE_T got=0;return ReadProcessMemory(handle_,reinterpret_cast<void*>(address),buffer,size,&got)&&got==size;
}
bool Process::write(uintptr_t address,const void* buffer,size_t size)const{
    if(!handle_||!writable_||address<0x10000||address>0x7fffffffffff||size==0||size>4096)return false;
    SIZE_T wrote=0;return WriteProcessMemory(handle_,reinterpret_cast<void*>(address),buffer,size,&wrote)&&wrote==size;
}
std::string Process::string(uintptr_t address,size_t limit)const{
    if(address<0x10000||limit>4096)return {};
    std::string result(limit,'\0');
    if(!read(address,result.data(),limit)){
        result.clear();for(size_t i=0;i<limit;i++){char ch=0;if(!read(address+i,&ch,1)||!ch)break;result+=ch;}
        return result;
    }
    auto end=result.find('\0');if(end!=std::string::npos)result.resize(end);return result;
}
Process::Module Process::module(const wchar_t* name)const{
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);
    if(snapshot==INVALID_HANDLE_VALUE)return {};
    Module result;MODULEENTRY32W entry{};entry.dwSize=sizeof entry;
    if(Module32FirstW(snapshot,&entry))do{if(_wcsicmp(name,entry.szModule)==0){result={reinterpret_cast<uintptr_t>(entry.modBaseAddr),entry.modBaseSize};break;}}while(Module32NextW(snapshot,&entry));
    CloseHandle(snapshot);return result;
}
uint32_t Reader::offset(const std::string& type,const std::string& member)const{
    const auto cls=classes_.find(type);if(cls==classes_.end())throw std::runtime_error("Missing class "+type);
    const auto field=cls->second.fields.find(member);if(field==cls->second.fields.end())throw std::runtime_error("Missing field "+type+"::"+member);
    return field->second;
}
std::optional<uint32_t> Reader::try_offset(const std::string& type,const std::string& member)const{
    const auto cls=classes_.find(type);if(cls==classes_.end())return std::nullopt;
    const auto field=cls->second.fields.find(member);if(field==cls->second.fields.end())return std::nullopt;
    return field->second;
}
bool Reader::resolve_class(const std::string& name,const std::vector<SectionView>& sections){
    std::string needle=name;needle+='\0';
    for(const auto& source:sections){
        if(source.name!=".rdata")continue;
        auto from=source.bytes.begin();
        while(from!=source.bytes.end()){
            auto found=std::search(from,source.bytes.end(),needle.begin(),needle.end());if(found==source.bytes.end())break;from=found+1;
            uintptr_t string_address=source.address+static_cast<size_t>(found-source.bytes.begin());
            const auto* pattern=reinterpret_cast<unsigned char*>(&string_address);
            for(const auto& data:sections){
                if(data.name!=".data")continue;
                auto cursor=data.bytes.begin();
                while(cursor!=data.bytes.end()){
                    auto reference=std::search(cursor,data.bytes.end(),pattern,pattern+8);if(reference==data.bytes.end())break;cursor=reference+1;
                    if(reference-data.bytes.begin()<8)continue;
                    uintptr_t ci=data.address+static_cast<size_t>(reference-data.bytes.begin())-8;
                    std::array<unsigned char,96> record{};if(!process_.read(ci,record.data(),record.size()))continue;
                    auto load=[&]<class T>(size_t at){T v{};std::memcpy(&v,record.data()+at,sizeof v);return v;};
                    if(load.operator()<uintptr_t>(0)!=ci)continue;
                    auto module=process_.string(load.operator()<uintptr_t>(16));if(module!="client"&&module!="client.dll")continue;
                    for(size_t layout:{size_t(0x20),size_t(0x18)}){
                        uint32_t size=load.operator()<uint32_t>(layout);uint16_t count=load.operator()<uint16_t>(layout+4);
                        uintptr_t fields=load.operator()<uintptr_t>(layout+16);
                        if(size==0||size>300000||count==0||count>2000||fields<0x10000)continue;
                        Class cls;cls.size=size;
                        std::vector<unsigned char> raw(count*32);if(!process_.read(fields,raw.data(),raw.size()))continue;
                        for(size_t i=0;i<count;i++){
                            uintptr_t ptr=0;uint32_t field_offset=0;std::memcpy(&ptr,raw.data()+32*i,8);std::memcpy(&field_offset,raw.data()+32*i+16,4);
                            auto field=process_.string(ptr);
                            if(!field.empty()&&field.size()<120&&field_offset<size&&field.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==std::string::npos)cls.fields.emplace(field,field_offset);
                        }
                        if(cls.fields.size()>count/2){classes_[name]=std::move(cls);return true;}
                    }
                }
            }
        }
    }return false;
}
Reader::~Reader(){restore_camera();}
bool Reader::attach(){
    restore_camera();
    error_.clear();classes_.clear();names_.clear();types_.clear();particle_names_.clear();
    entity_global_=matrix_address_=particle_sys_=proj_sys_ptr_=0;
    pm_vec_offset_=0;cp_layout_probed_=false;proj_layout_probed_=false;
    camera_={};camera_orig_saved_=camera_applied_=false;
    if(!process_.attach()){error_="Dota 2 is not running or memory access failed";return false;}
    client_=process_.module(L"client.dll");if(!client_.base){error_="client.dll is not loaded";return false;}
    particles_mod_=process_.module(L"particles.dll");
    IMAGE_DOS_HEADER dos=process_.value<IMAGE_DOS_HEADER>(client_.base);
    IMAGE_NT_HEADERS64 pe=process_.value<IMAGE_NT_HEADERS64>(client_.base+dos.e_lfanew);
    if(dos.e_magic!=IMAGE_DOS_SIGNATURE||pe.Signature!=IMAGE_NT_SIGNATURE){error_="Invalid client PE headers";return false;}
    std::vector<SectionView> sections;
    for(int i=0;i<pe.FileHeader.NumberOfSections;i++){
        auto header=process_.value<IMAGE_SECTION_HEADER>(client_.base+dos.e_lfanew+24+pe.FileHeader.SizeOfOptionalHeader+i*sizeof(IMAGE_SECTION_HEADER));
        char title[9]{};std::memcpy(title,header.Name,8);std::string name=title;
        if(name!=".text"&&name!=".rdata"&&name!=".data")continue;
        SectionView section{name,client_.base+header.VirtualAddress,std::vector<unsigned char>(header.Misc.VirtualSize)};
        if(process_.read(section.address,section.bytes.data(),section.bytes.size()))sections.push_back(std::move(section));
    }
    // Match the assignment of the entity-system singleton and its RIP-relative address.
    for(const auto& section:sections)if(section.name==".text")for(size_t i=0;i+13<section.bytes.size();i++){
        const auto* b=section.bytes.data()+i;
        if(b[0]==0x48&&b[1]==0x89&&b[2]==0x0d&&b[7]==0xe9&&b[12]==0xcc){
            int32_t disp=0;std::memcpy(&disp,b+3,4);auto candidate=section.address+i+7+disp;
            if(candidate>=client_.base&&candidate<client_.base+client_.size){if(entity_global_&&entity_global_!=candidate){error_="Ambiguous entity-system signature";return false;}entity_global_=candidate;}
        }
    }
    if(!entity_global_){error_="Current entity-system signature was not found";return false;}
    // This is the current ScreenTransform path. Follow its own view getter and offsets.
    const unsigned char projection_pattern[]{0x33,0xd2,0x48,0x8b,0xc8,0x4c,0x8b,0x00,0x41,0xff,0x50,0x30,0x48,0x8b,0xd6,0x48,0x8d,0x4c,0x24,0x20,0x48,0x8b,0xd8};
    for(const auto& section:sections)if(section.name==".text"){
        auto cursor=section.bytes.begin();
        while(cursor!=section.bytes.end()){
            auto match=std::search(cursor,section.bytes.end(),std::begin(projection_pattern),std::end(projection_pattern));if(match==section.bytes.end())break;cursor=match+1;
            size_t at=static_cast<size_t>(match-section.bytes.begin());if(at<5||at+37>=section.bytes.size()||section.bytes[at-5]!=0xe8)continue;
            int32_t displacement=0;std::memcpy(&displacement,section.bytes.data()+at-4,4);uintptr_t getter=section.address+at+displacement;
            auto code=process_.value<std::array<unsigned char,8>>(getter);
            if(code[0]!=0x48||code[1]!=0x8d||code[2]!=0x05||code[7]!=0xc3)continue;
            std::memcpy(&displacement,code.data()+3,4);uintptr_t view=getter+7+displacement;
            auto vt=process_.value<uintptr_t>(view);auto view_getter=process_.value<uintptr_t>(vt+6*8);
            auto view_code=process_.value<std::array<unsigned char,16>>(view_getter);
            if(view_code[5]!=0x48||view_code[6]!=0x8d||view_code[7]!=0x41)continue;
            uint32_t matrix_offset=0;std::memcpy(&matrix_offset,section.bytes.data()+at+34,4);
            if(matrix_offset>4096)continue;
            matrix_address_=view+view_code[8]+matrix_offset;
            break;
        }
    }
    const char* required[]{"C_BaseEntity","CGameSceneNode","C_DOTA_BaseNPC","C_DOTA_BaseNPC_Hero","C_DOTABaseAbility","C_DOTA_Item","C_DOTA_UnitInventory","C_DOTAPlayerController","CBasePlayerController","CDOTA_Modifier_Teleporting"};
    for(const auto* name:required)if(!resolve_class(name,sections)){error_="Cannot resolve runtime schema "+std::string(name);return false;}
    const char* optional[]{"C_DOTAGamerulesProxy","C_DOTAGamerules","C_DOTA_DataNonSpectator","CRoshanPhaseInfo","C_DOTA_Item_Rune"};
    for(const auto* name:optional)resolve_class(name,sections);
    camera_=resolve_camera_addresses(sections);
    bool pms_realloc=false;
    uintptr_t pms_addr=resolve_game_system(process_,sections,"CGameParticleManagerSystem",pms_realloc);
    particle_sys_=(pms_addr&&pms_realloc)?process_.value<uintptr_t>(pms_addr):pms_addr;
    proj_sys_ptr_=resolve_game_system(process_,sections,"C_DOTA_ProjectileManager",proj_sys_realloc_);
    system_=process_.value<uintptr_t>(entity_global_);
    if(!system_){error_="Entity system is waiting for a map";return false;}
    int best=0;
    for(uint32_t start=0x10;start<=0x40;start+=8)for(uint32_t stride:{0x70u,0x78u,0x80u,0x88u}){
        int score=0;
        for(uint32_t page=0;page<64;page++){
            uintptr_t chunk=process_.value<uintptr_t>(system_+start+page*8);if(!chunk)continue;
            std::vector<unsigned char> block(stride*512);if(!process_.read(chunk,block.data(),block.size()))continue;
            for(uint32_t i=0;i<512;i++){
                uintptr_t instance=0;uint32_t handle=0;
                std::memcpy(&instance,block.data()+stride*i,8);std::memcpy(&handle,block.data()+stride*i+16,4);
                auto identity=chunk+stride*i;
                if(instance>0x10000&&(handle&0x7fff)==page*512+i&&process_.value<uintptr_t>(instance+16)==identity)score++;
            }
        }
        if(score>best){best=score;chunk_offset_=start;stride_=stride;}
    }
    if(best<1){error_="Cannot validate the current entity identity layout";return false;}
    return true;
}
void Reader::restore_camera(){
    if(!camera_applied_||!camera_orig_saved_||!process_.alive()||!process_.writable()||!camera_.valid())return;
    auto write_cvar_flt=[&](uintptr_t cvar,float val){
        if(!cvar)return;
        uintptr_t ptr=process_.value<uintptr_t>(cvar+8);
        if(ptr>0x10000&&ptr<0x7fffffffffff)process_.write_value(ptr+0x58,val);
    };
    write_cvar_flt(camera_.distance_cvar,orig_distance_);
    process_.write_value(camera_.distance_cache,orig_distance_);
    write_cvar_flt(camera_.farz_cvar,orig_farz_);
    write_cvar_flt(camera_.pitch_cvar,orig_pitch_);
    if(camera_.fog_cvar){
        uintptr_t ptr=process_.value<uintptr_t>(camera_.fog_cvar+8);
        if(ptr>0x10000&&ptr<0x7fffffffffff)process_.write_value(ptr+0x58,orig_fog_);
    }
    camera_applied_=false;
}
bool Reader::apply_camera(bool enabled,float distance,bool disable_fog,bool override_farz,float pitch){
    if(!process_.alive()||!camera_.valid())return false;
    if(!enabled){restore_camera();return true;}
    if(!process_.writable())return false;
    uintptr_t dist_ptr=process_.value<uintptr_t>(camera_.distance_cvar+8);
    if(dist_ptr<0x10000||dist_ptr>0x7fffffffffff)return false;
    float cur_cvar=process_.value<float>(dist_ptr+0x58);
    float cur_cache=process_.value<float>(camera_.distance_cache);
    if(!std::isfinite(cur_cvar)||cur_cvar<200||cur_cvar>10000)return false;
    if(!camera_orig_saved_){
        orig_distance_=cur_cvar;
        if(camera_.farz_cvar){uintptr_t p=process_.value<uintptr_t>(camera_.farz_cvar+8);if(p>0x10000)orig_farz_=process_.value<float>(p+0x58);}
        if(camera_.fog_cvar){uintptr_t p=process_.value<uintptr_t>(camera_.fog_cvar+8);if(p>0x10000)orig_fog_=process_.value<uint8_t>(p+0x58);}
        if(camera_.pitch_cvar){uintptr_t p=process_.value<uintptr_t>(camera_.pitch_cvar+8);if(p>0x10000)orig_pitch_=process_.value<float>(p+0x58);}
        camera_orig_saved_=true;
    }
    float target_dist=std::clamp(distance,900.0f,3000.0f);
    bool ok=process_.write_value(dist_ptr+0x58,target_dist);
    if(std::isfinite(cur_cache)&&cur_cache>=200&&cur_cache<=10000)ok&=process_.write_value(camera_.distance_cache,target_dist);
    if(camera_.farz_cvar){
        uintptr_t p=process_.value<uintptr_t>(camera_.farz_cvar+8);
        if(p>0x10000&&p<0x7fffffffffff){
            float farz=override_farz?std::max(10000.0f,target_dist*4.5f):orig_farz_;
            process_.write_value(p+0x58,farz);
        }
    }
    if(camera_.fog_cvar){
        uintptr_t p=process_.value<uintptr_t>(camera_.fog_cvar+8);
        if(p>0x10000&&p<0x7fffffffffff){
            uint8_t fog=disable_fog?0u:orig_fog_;
            process_.write_value(p+0x58,fog);
        }
    }
    if(camera_.pitch_cvar){
        uintptr_t p=process_.value<uintptr_t>(camera_.pitch_cvar+8);
        if(p>0x10000&&p<0x7fffffffffff){
            process_.write_value(p+0x58,std::clamp(pitch,40.0f,85.0f));
        }
    }
    if(ok)camera_applied_=true;
    return ok;
}
uintptr_t Reader::entity(uint32_t handle)const{
    if(handle==0xffffffff)return 0;auto index=handle&0x7fff;
    auto chunk=process_.value<uintptr_t>(system_+chunk_offset_+8*(index>>9));if(!chunk)return 0;
    auto identity=chunk+stride_*(index&511);
    return process_.value<uint32_t>(identity+16)==handle?process_.value<uintptr_t>(identity):0;
}
std::string Reader::name(uintptr_t identity,uint32_t handle){
    if(auto it=names_.find(handle);it!=names_.end())return it->second;
    auto result=process_.string(process_.value<uintptr_t>(identity+32));
    if(result.empty())result=process_.string(process_.value<uintptr_t>(identity+24));
    names_[handle]=result;return result;
}
std::vector<uint32_t> Reader::vector_handles(uintptr_t at,int maximum,bool embedded)const{
    auto count=process_.value<int32_t>(at);if(count<0||count>maximum)return {};
    uintptr_t data=embedded?at+4:process_.value<uintptr_t>(at+8);
    if(data<0x10000||data>0x7fffffffffff)return {};
    std::vector<uint32_t> values(count);if(!values.empty()&&!process_.read(data,values.data(),values.size()*4))values.clear();return values;
}
Ability Reader::ability(uint32_t handle,int slot,bool item){
    Ability result;auto address=entity(handle);if(!address)return result;
    auto identity=process_.value<uintptr_t>(address+16);result.index=static_cast<int>(handle&0x7fff);result.slot=slot;result.name=name(identity,handle);
    result.level=process_.value<int>(address+offset("C_DOTABaseAbility","m_iLevel"));
    result.cooldown=process_.value<float>(address+offset("C_DOTABaseAbility","m_fCooldown"));
    if(auto cdlen_off=try_offset("C_DOTABaseAbility","m_flCooldownLength"))result.cooldown_max=process_.value<float>(address+*cdlen_off);
    result.casting=process_.value<bool>(address+offset("C_DOTABaseAbility","m_bInAbilityPhase"));
    if(auto cs_off=try_offset("C_DOTABaseAbility","m_flCastStartTime"))result.cast_start=process_.value<float>(address+*cs_off);
    if(auto ch_off=try_offset("C_DOTABaseAbility","m_flChannelStartTime")){
        result.channel_start=process_.value<float>(address+*ch_off);
        if(result.channel_start>.1f)result.casting=true;
    }
    if(auto mana_off=try_offset("C_DOTABaseAbility","m_iManaCost"))result.mana_cost=process_.value<int>(address+*mana_off);
    if(auto hidden_off=try_offset("C_DOTABaseAbility","m_bHidden"))result.hidden=process_.value<bool>(address+*hidden_off);
    if(item)result.charges=process_.value<int>(address+offset("C_DOTA_Item","m_iCurrentCharges"));
    return result;
}
FastFrameReader Reader::fast_reader()const{
    FastFrameReader f;
    f.handle=process_.native_handle();
    f.matrix_address=matrix_address_;
    if(auto off=try_offset("CGameSceneNode","m_vecAbsOrigin"))f.origin_offset=*off;
    return f;
}
bool FastFrameReader::sync(World& world)const{
    if(!handle||!matrix_address)return false;
    SIZE_T got=0;
    std::array<float,16> m{};
    if(ReadProcessMemory(handle,reinterpret_cast<const void*>(matrix_address),m.data(),sizeof m,&got)&&got==sizeof m){
        bool valid=std::all_of(m.begin(),m.end(),[](float v){return std::isfinite(v)&&std::abs(v)<10000000;})&&
            std::abs(m[0])>.001f&&std::abs(m[0])<10&&std::abs(m[5])>.001f&&(std::abs(m[13])+std::abs(m[14]))>.01f;
        if(valid){world.matrix=m;world.matrix_valid=true;}
    }
    if(origin_offset){
        for(auto& unit:world.units){
            if(unit.dormant||!unit.alive||unit.node_address<0x10000||unit.node_address>0x7fffffffffff)continue;
            Vec3 pos{};
            if(ReadProcessMemory(handle,reinterpret_cast<const void*>(unit.node_address+origin_offset),&pos,sizeof pos,&got)&&got==sizeof pos&&
               std::isfinite(pos.x)&&std::isfinite(pos.y)&&std::abs(pos.x)<30000&&std::abs(pos.y)<30000){
                unit.position=pos;
            }
        }
    }
    return world.matrix_valid;
}
std::string Reader::rtti(uintptr_t instance){
    auto vtable=process_.value<uintptr_t>(instance);if(auto it=types_.find(vtable);it!=types_.end())return it->second;
    auto locator=process_.value<uintptr_t>(vtable-8);auto rva=process_.value<uint32_t>(locator+12);
    std::string result;
    if(locator>=client_.base&&locator<client_.base+client_.size&&rva<client_.size)result=process_.string(client_.base+rva+16);
    else if(particles_mod_.base&&locator>=particles_mod_.base&&locator<particles_mod_.base+particles_mod_.size&&rva<particles_mod_.size)result=process_.string(particles_mod_.base+rva+16);
    types_[vtable]=result;return result;
}
std::string Reader::particle_resource_name(uintptr_t res_ptr){
    if(res_ptr<0x10000||res_ptr>0x7fffffffffff)return {};
    if(auto it=particle_names_.find(res_ptr);it!=particle_names_.end())return it->second;
    uintptr_t str_slot=process_.value<uintptr_t>(res_ptr+8);
    std::string out;
    if(str_slot>0x10000&&str_slot<0x7fffffffffff){
        uintptr_t str_ptr=process_.value<uintptr_t>(str_slot);
        if(str_ptr>0x10000&&str_ptr<0x7fffffffffff)out=process_.string(str_ptr,220);
    }
    if(particle_names_.size()>8192)particle_names_.clear();
    particle_names_[res_ptr]=out;
    return out;
}
bool Reader::read_particle_cp(uintptr_t coll,int cp_index,Vec3& out){
    if(coll<0x10000||coll>0x7fffffffffff||cp_index<0||cp_index>15)return false;
    if(!cp_layout_probed_){
        cp_layout_probed_=true;
        uintptr_t cvt=process_.value<uintptr_t>(coll);
        uintptr_t vf24=cvt>0x10000?process_.value<uintptr_t>(cvt+24*8):0;
        std::array<unsigned char,32> code{};
        if(vf24>0x10000&&process_.read(vf24,code.data(),code.size())){
            // Verify: 48 8b 81 [idx_off] 48 63 d2 0f b6 14 10 48 69 c2 [stride] 48 03 81 [arr_off]
            if(code[0]==0x48&&code[1]==0x8B&&code[2]==0x81&&code[14]==0x48&&code[15]==0x69&&code[16]==0xC2&&code[21]==0x48&&code[22]==0x03&&code[23]==0x81){
                uint32_t idx_off=0,stride=0,arr_off=0;
                std::memcpy(&idx_off,code.data()+3,4);
                std::memcpy(&stride,code.data()+17,4);
                std::memcpy(&arr_off,code.data()+24,4);
                if(idx_off>=0x100&&idx_off<0x600&&stride>=0x60&&stride<=0x200&&arr_off>=0x100&&arr_off<0x600){
                    cp_idx_off_=idx_off;cp_max_off_=idx_off-4;cp_stride_=stride;cp_arr_off_=arr_off;
                }
            }
        }
    }
    int32_t max_cp=process_.value<int32_t>(coll+cp_max_off_);
    if(max_cp<cp_index||max_cp>256)return false;
    uintptr_t tbl=process_.value<uintptr_t>(coll+cp_idx_off_);
    uintptr_t arr=process_.value<uintptr_t>(coll+cp_arr_off_);
    if(tbl<0x10000||arr<0x10000||tbl>0x7fffffffffff||arr>0x7fffffffffff)return false;
    uint8_t slot=process_.value<uint8_t>(tbl+cp_index);
    if(slot==0xFF)return false;
    Vec3 v{};
    if(!process_.read(arr+static_cast<size_t>(slot)*cp_stride_,&v,sizeof v))return false;
    if(!is_valid_world_pos(v))return false;
    out=v;
    return true;
}
std::string map_zone_name(const Vec3& pos,bool ru){
    // Dota 2 map bounds: approx [-7500..+7500] x [-7500..+7500]
    if(std::hypot(pos.x+2450.0f,pos.y-1900.0f)<950.0f||std::hypot(pos.x-2500.0f,pos.y+1900.0f)<950.0f)return ru?"РОШАН":"ROSHAN";
    if(pos.x<-5000.0f&&pos.y<-4800.0f)return ru?"БАЗА СВЕТ":"RADIANT BASE";
    if(pos.x>5000.0f&&pos.y>4800.0f)return ru?"БАЗА ТЬМА":"DIRE BASE";
    if(pos.x<-4600.0f||pos.y>4600.0f)return "TOP";
    if(pos.x>4600.0f||pos.y<-4600.0f)return "BOT";
    if(std::abs(pos.x-pos.y)<1450.0f)return "MID";
    return pos.y>pos.x?(ru?"ЛЕС ТОП":"TOP JUNGLE"):(ru?"ЛЕС БОТ":"BOT JUNGLE");
}
std::optional<FogEvent> classify_particle(uint32_t id,const std::string& vpcf,const Vec3& cp0,const Vec3& cp1,const std::string& owner_hero,int owner_team,bool owner_dormant,int local_team){
    if(!is_valid_world_pos(cp0))return std::nullopt;
    if(owner_team!=0&&local_team!=0&&owner_team==local_team)return std::nullopt;
    FogEvent ev;
    ev.id=id;
    ev.team=owner_team;
    ev.position=cp0;
    ev.target=cp1;
    ev.has_target=is_valid_world_pos(cp1)&&distance(cp0,cp1)>40.0f;
    ev.in_fog=owner_dormant;
    ev.path=vpcf;
    ev.hero=!owner_hero.empty()?short_hero_name(owner_hero):extract_hero_from_vpcf(vpcf);
    auto has=[&](const char* sub){return vpcf.find(sub)!=std::string::npos;};
    if(has("teleport_start")){
        ev.kind="tp_start";ev.label="TP START";ev.icon_kind="items";ev.icon_name="tpscroll";ev.radius=105;ev.ttl=3.5f;
        return ev;
    }
    if(has("teleport_end")||has("furion_teleport")||has("wisp_relocate")||has("darkrift")||has("dark_rift")){
        ev.kind="tp_end";ev.label=has("relocate")?"RELOCATE":has("dark")?"DARK RIFT":"TP";
        ev.icon_kind="items";ev.icon_name="tpscroll";ev.radius=120;ev.ttl=4.0f;
        return ev;
    }
    if(has("smoke_of_deceit")){
        ev.kind="smoke";ev.label="SMOKE!";ev.icon_kind="items";ev.icon_name="smoke_of_deceit";ev.radius=300;ev.ttl=5.5f;
        return ev;
    }
    if(has("blink_dagger")){
        ev.kind="blink";ev.label="BLINK";ev.icon_kind="items";ev.icon_name="blink";ev.radius=90;ev.ttl=4.0f;
        return ev;
    }
    if(has("roshan_slam")||has("roshan_spawn")||has("aegis")){
        ev.kind="roshan";ev.label="ROSHAN";ev.icon_kind="items";ev.icon_name="aegis";ev.radius=350;ev.ttl=5.5f;
        return ev;
    }
    if(has("shrapnel_launch")){ev.kind="spell";ev.label="Shrapnel";ev.hero="sniper";ev.icon_kind="abilities";ev.icon_name="sniper_shrapnel";ev.radius=0;ev.ttl=3.0f;return ev;}
    if(has("shrapnel")){ev.kind="spell";ev.label="Shrapnel";ev.hero="sniper";ev.icon_kind="abilities";ev.icon_name="sniper_shrapnel";ev.radius=450;ev.ttl=3.5f;return ev;}
    if(has("sun_strike")){ev.kind="spell";ev.label="Sun Strike";ev.hero="invoker";ev.icon_kind="abilities";ev.icon_name="invoker_sun_strike";ev.radius=175;ev.ttl=2.5f;return ev;}
    if(has("torrent")){ev.kind="spell";ev.label="Torrent";ev.hero="kunkka";ev.icon_kind="abilities";ev.icon_name="kunkka_torrent";ev.radius=225;ev.ttl=2.5f;return ev;}
    if(has("light_strike")){ev.kind="spell";ev.label="Light Strike";ev.hero="lina";ev.icon_kind="abilities";ev.icon_name="lina_light_strike_array";ev.radius=250;ev.ttl=2.0f;return ev;}
    if(has("split_earth")){ev.kind="spell";ev.label="Split Earth";ev.hero="leshrac";ev.icon_kind="abilities";ev.icon_name="leshrac_split_earth";ev.radius=225;ev.ttl=2.0f;return ev;}
    if(has("invoker_emp")){ev.kind="spell";ev.label="EMP";ev.hero="invoker";ev.icon_kind="abilities";ev.icon_name="invoker_emp";ev.radius=675;ev.ttl=3.2f;return ev;}
    if(has("blackhole")||has("black_hole")){ev.kind="spell";ev.label="Black Hole";ev.hero="enigma";ev.icon_kind="abilities";ev.icon_name="enigma_black_hole";ev.radius=420;ev.ttl=4.2f;return ev;}
    if(has("echo_stomp")){ev.kind="spell";ev.label="Echo Stomp";ev.hero="elder_titan";ev.icon_kind="abilities";ev.icon_name="elder_titan_echo_stomp";ev.radius=475;ev.ttl=2.2f;return ev;}
    if(has("earth_splitter")){ev.kind="spell";ev.label="Earth Splitter";ev.hero="elder_titan";ev.icon_kind="abilities";ev.icon_name="elder_titan_earth_splitter";ev.radius=315;ev.ttl=3.2f;return ev;}
    if(has("meathook")||has("meat_hook")){ev.kind="spell";ev.label="Meat Hook";ev.hero="pudge";ev.icon_kind="abilities";ev.icon_name="pudge_meat_hook";ev.radius=0;ev.ttl=2.5f;return ev;}
    if(has("spell_arrow")){ev.kind="spell";ev.label="Sacred Arrow";ev.hero="mirana";ev.icon_kind="abilities";ev.icon_name="mirana_arrow";ev.radius=0;ev.ttl=3.0f;return ev;}
    if(has("assassinate")||has("sniper_crosshair")){ev.kind="spell";ev.label="Assassinate";ev.hero="sniper";ev.icon_kind="abilities";ev.icon_name="sniper_assassinate";ev.radius=0;ev.ttl=3.0f;return ev;}
    if(has("charge_of_darkness")){ev.kind="spell";ev.label="Charge!";ev.hero="spirit_breaker";ev.icon_kind="abilities";ev.icon_name="spirit_breaker_charge_of_darkness";ev.radius=0;ev.ttl=4.0f;return ev;}
    if(has("bloodritual")){ev.kind="spell";ev.label="Blood Rite";ev.hero="bloodseeker";ev.icon_kind="abilities";ev.icon_name="bloodseeker_blood_bath";ev.radius=600;ev.ttl=3.2f;return ev;}
    if(has("ice_blast")){ev.kind="spell";ev.label="Ice Blast";ev.hero="ancient_apparition";ev.icon_kind="abilities";ev.icon_name="ancient_apparition_ice_blast";ev.radius=275;ev.ttl=4.0f;return ev;}
    if(has("chronosphere")){ev.kind="spell";ev.label="Chronosphere";ev.hero="faceless_void";ev.icon_kind="abilities";ev.icon_name="faceless_void_chronosphere";ev.radius=450;ev.ttl=4.5f;return ev;}
    if(has("reverse_polarity")){ev.kind="spell";ev.label="Reverse Polarity";ev.hero="magnataur";ev.icon_kind="abilities";ev.icon_name="magnataur_reverse_polarity";ev.radius=410;ev.ttl=2.5f;return ev;}
    if(has("ravage")){ev.kind="spell";ev.label="Ravage";ev.hero="tidehunter";ev.icon_kind="abilities";ev.icon_name="tidehunter_ravage";ev.radius=0;ev.ttl=2.5f;return ev;}
    if(has("epicenter")){ev.kind="spell";ev.label="Epicenter";ev.hero="sand_king";ev.icon_kind="abilities";ev.icon_name="sandking_epicenter";ev.radius=525;ev.ttl=3.5f;return ev;}
    if(has("rain_of_chaos")){ev.kind="spell";ev.label="Chaotic Offering";ev.hero="warlock";ev.icon_kind="abilities";ev.icon_name="warlock_rain_of_chaos";ev.radius=600;ev.ttl=3.0f;return ev;}
    if(has("underlord_pit")){ev.kind="spell";ev.label="Pit of Malice";ev.hero="abyssal_underlord";ev.icon_kind="abilities";ev.icon_name="abyssal_underlord_pit_of_malice";ev.radius=400;ev.ttl=3.5f;return ev;}
    if(has("static_storm")){ev.kind="spell";ev.label="Static Storm";ev.hero="disruptor";ev.icon_kind="abilities";ev.icon_name="disruptor_static_storm";ev.radius=500;ev.ttl=4.0f;return ev;}
    if(has("midnight_pulse")){ev.kind="spell";ev.label="Midnight Pulse";ev.hero="enigma";ev.icon_kind="abilities";ev.icon_name="enigma_midnight_pulse";ev.radius=550;ev.ttl=4.0f;return ev;}
    if(has("macropyre")){ev.kind="spell";ev.label="Macropyre";ev.hero="jakiro";ev.icon_kind="abilities";ev.icon_name="jakiro_macropyre";ev.radius=0;ev.ttl=3.5f;return ev;}
    if(has("freezing_field")){ev.kind="spell";ev.label="Freezing Field";ev.hero="crystal_maiden";ev.icon_kind="abilities";ev.icon_name="crystal_maiden_freezing_field";ev.radius=810;ev.ttl=4.0f;return ev;}
    if(has("ice_vortex")){ev.kind="spell";ev.label="Ice Vortex";ev.hero="ancient_apparition";ev.icon_kind="abilities";ev.icon_name="ancient_apparition_ice_vortex";ev.radius=300;ev.ttl=3.5f;return ev;}
    if(has("ghostship")){ev.kind="spell";ev.label="Ghostship";ev.hero="kunkka";ev.icon_kind="abilities";ev.icon_name="kunkka_ghostship";ev.radius=425;ev.ttl=3.2f;return ev;}
    if(has("fur_army")){ev.kind="spell";ev.label="Wukong's Command";ev.hero="monkey_king";ev.icon_kind="abilities";ev.icon_name="monkey_king_fur_army";ev.radius=780;ev.ttl=4.0f;return ev;}
    if(has("meteor_hammer")){ev.kind="spell";ev.label="Meteor Hammer";ev.icon_kind="items";ev.icon_name="meteor_hammer";ev.radius=315;ev.ttl=3.0f;return ev;}
    if(has("tinker_rearm")){ev.kind="spell";ev.label="Rearm";ev.hero="tinker";ev.icon_kind="abilities";ev.icon_name="tinker_rearm";ev.radius=0;ev.ttl=3.0f;return ev;}
    if(!ev.hero.empty()&&has("particles/units/heroes/")){
        // Generic hero spell particle — ONLY used when that hero is genuinely in Fog of War!
        auto slash=vpcf.rfind('/');
        std::string stem=slash!=std::string::npos?vpcf.substr(slash+1):vpcf;
        if(stem.ends_with(".vpcf"))stem.resize(stem.size()-5);
        std::string ab_icon=stem;
        for(const char* suf:{"_cast","_start","_end","_aoe","_area","_ground","_team","_enemy","_base","_core","_main","_launch","_v2","_fx"})
            if(ab_icon.ends_with(suf))ab_icon.resize(ab_icon.size()-std::strlen(suf));
        ev.kind="fog_cast";
        ev.label=clean_ability_label(stem,ev.hero);
        ev.icon_kind="abilities";
        ev.icon_name=ab_icon;
        ev.radius=0; // Never draw arbitrary fake pink ovals for generic spells
        ev.ttl=3.2f;
        return ev;
    }
    return std::nullopt;
}
void Reader::poll_particles(World& world,const std::unordered_map<int,size_t>& unit_by_index){
    if(!particle_sys_)return;
    uintptr_t pm=process_.value<uintptr_t>(particle_sys_+0x18);
    if(pm<0x10000||pm>0x7fffffffffff)return;
    world.particle_manager_ready=true;
    if(!pm_vec_offset_){
        for(uint32_t off=0x60;off<=0xE0;off+=8){
            int32_t c=process_.value<int32_t>(pm+off);
            uintptr_t a=process_.value<uintptr_t>(pm+off+8);
            if(c>=1&&c<=25000&&a>0x10000&&a<0x7fffffffffff){
                uintptr_t el0=process_.value<uintptr_t>(a);
                uintptr_t eff0=el0>0x10000?process_.value<uintptr_t>(el0+0x10):0;
                if(eff0>0x10000&&rtti(eff0)==".?AVCNewParticleEffect@@"){pm_vec_offset_=off;break;}
            }
        }
        if(!pm_vec_offset_)pm_vec_offset_=0x98;
    }
    int32_t count=process_.value<int32_t>(pm+pm_vec_offset_);
    uintptr_t data=process_.value<uintptr_t>(pm+pm_vec_offset_+8);
    if(count<=0||count>25000||data<0x10000||data>0x7fffffffffff)return;
    world.live_particles=static_cast<size_t>(count);
    size_t limit=std::min(static_cast<size_t>(count),size_t(2048));
    std::vector<uintptr_t> ptrs(limit);
    if(!process_.read(data,ptrs.data(),limit*sizeof(uintptr_t)))return;
    std::vector<FogEvent> tp_starts,tp_ends;
    for(size_t i=0;i<limit;i++){
        uintptr_t el=ptrs[i];
        if(el<0x10000||el>0x7fffffffffff)continue;
        std::array<unsigned char,0x50> cbuf{};
        if(!process_.read(el,cbuf.data(),cbuf.size()))continue;
        uintptr_t eff=0,res=0;uint32_t pid=0,owner_h=0xffffffff;
        std::memcpy(&eff,cbuf.data()+0x10,8);
        std::memcpy(&pid,cbuf.data()+0x38,4);
        std::memcpy(&res,cbuf.data()+0x40,8);
        std::memcpy(&owner_h,cbuf.data()+0x48,4);
        if(eff<0x10000||res<0x10000)continue;
        std::string vpcf=particle_resource_name(res);
        if(!particle_is_interesting_path(vpcf))continue;
        uintptr_t coll=process_.value<uintptr_t>(eff+0x20);
        Vec3 cp0{},cp1{};
        if(!read_particle_cp(coll,0,cp0))continue;
        read_particle_cp(coll,1,cp1);
        std::string owner_hero;int owner_team=0;bool owner_dormant=false;
        if(owner_h!=0xffffffff){
            int oidx=static_cast<int>(owner_h&0x7fff);
            if(auto it=unit_by_index.find(oidx);it!=unit_by_index.end()){
                const auto& u=world.units[it->second];
                owner_hero=u.name;owner_team=u.team;owner_dormant=u.dormant;
            }
        }
        auto ev=classify_particle(pid,vpcf,cp0,cp1,owner_hero,owner_team,owner_dormant,world.local_team);
        if(!ev)continue;
        bool near_ally_hero=false,near_vis_enemy=false,hero_is_dormant=false,hero_matched=false;
        for(const auto& u:world.units){
            if(!u.hero||!u.alive||u.illusion||u.secondary)continue;
            float d=distance(u.position,ev->position);
            if(!u.dormant&&u.team==world.local_team&&d<360.0f){near_ally_hero=true;if(ev->hero.empty()||short_hero_name(u.name)==ev->hero)ev->team=u.team;}
            if(!u.dormant&&u.team!=world.local_team&&d<420.0f){near_vis_enemy=true;if(ev->hero.empty())ev->hero=short_hero_name(u.name);ev->team=u.team;}
            if(!ev->hero.empty()&&ev->hero==short_hero_name(u.name)){
                hero_matched=true;
                ev->team=u.team;
                if(u.dormant){hero_is_dormant=true;ev->in_fog=true;}
            }
        }
        if(ev->team==world.local_team&&world.local_team!=0)continue;
        // Generic hero fog_cast MUST genuinely belong to a hero currently in Fog of War (never visible heroes/creeps!)
        if(ev->kind=="fog_cast"&&(near_ally_hero||near_vis_enemy||(hero_matched&&!hero_is_dormant)))continue;
        if(!near_vis_enemy&&!near_ally_hero)ev->in_fog=true;
        if(ev->kind=="tp_start")tp_starts.push_back(*ev);
        else if(ev->kind=="tp_end")tp_ends.push_back(*ev);
        world.fog_events.push_back(std::move(*ev));
    }
    // Pair particle TP starts & ends into World::teleports (avoid duplicating modifier TPs)
    for(const auto& end_ev:tp_ends){
        bool dup=false;
        for(const auto& existing:world.teleports)if(distance(existing.end,end_ev.position)<220.0f){dup=true;break;}
        if(dup)continue;
        Teleport tp;
        tp.hero=-1;tp.team=end_ev.team?end_ev.team:(world.local_team==2?3:2);
        tp.hero_name=end_ev.hero.empty()?"":"npc_dota_hero_"+end_ev.hero;
        tp.start=end_ev.position;tp.end=end_ev.position;tp.duration=3.0f;tp.from_particle=true;
        // Match a teleport_start particle by hero or closest pair
        for(const auto& st:tp_starts){
            if((!end_ev.hero.empty()&&st.hero==end_ev.hero)||(end_ev.hero.empty()&&distance(st.position,end_ev.position)>400.0f)){
                tp.start=st.position;
                if(tp.hero_name.empty()&&!st.hero.empty())tp.hero_name="npc_dota_hero_"+st.hero;
                break;
            }
        }
        world.teleports.push_back(std::move(tp));
    }
}
void Reader::poll_projectiles(World& world,const std::unordered_map<int,size_t>& unit_by_index){
    if(!proj_sys_ptr_)return;
    uintptr_t proj=proj_sys_realloc_?process_.value<uintptr_t>(proj_sys_ptr_):proj_sys_ptr_;
    if(proj<0x10000||proj>0x7fffffffffff)return;
    world.projectile_manager_ready=true;
    if(!proj_layout_probed_){
        proj_layout_probed_=true;
        uintptr_t pvt=process_.value<uintptr_t>(proj);
        uintptr_t vf3=pvt>0x10000?process_.value<uintptr_t>(pvt+3*8):0;
        std::array<unsigned char,96> code{};
        if(vf3>0x10000&&process_.read(vf3,code.data(),code.size())){
            for(size_t i=0;i+7<code.size();i++){
                if(code[i]==0x48&&code[i+1]==0x83&&code[i+2]==0xC1&&code[i+3]>=0x20&&code[i+3]<=0x80)proj_track_off_=code[i+3];
                if(code[i]==0x49&&code[i+1]==0x8D&&code[i+2]==0x8F){
                    uint32_t off=0;std::memcpy(&off,code.data()+i+3,4);
                    if(off>=0x1000&&off<=0x4000)proj_linear_off_=off;
                }
            }
        }
    }
    std::array<uintptr_t,1024> track_ptrs{},lin_ptrs{};
    if(process_.read(proj+proj_track_off_,track_ptrs.data(),sizeof track_ptrs)){
        for(size_t i=0;i<track_ptrs.size();i++){
            uintptr_t p=track_ptrs[i];
            if(p<0x10000||p>0x7fffffffffff)continue;
            std::array<unsigned char,0x58> buf{};
            if(!process_.read(p,buf.data(),buf.size()))continue;
            Vec3 pos{},tgt_pos{};uint32_t src_h=0xffffffff,tgt_h=0xffffffff;uintptr_t eff=0;
            std::memcpy(&pos,buf.data()+0x0C,sizeof pos);
            std::memcpy(&src_h,buf.data()+0x18,4);
            std::memcpy(&tgt_h,buf.data()+0x1C,4);
            std::memcpy(&tgt_pos,buf.data()+0x24,sizeof tgt_pos);
            std::memcpy(&eff,buf.data()+0x50,8);
            if(!is_valid_world_pos(pos))continue;
            Projectile pr;
            pr.id=static_cast<int>(i);pr.linear=false;pr.position=pos;pr.start=pos;pr.end=is_valid_world_pos(tgt_pos)?tgt_pos:pos;
            if(src_h!=0xffffffff){
                pr.source_index=static_cast<int>(src_h&0x7fff);
                if(auto it=unit_by_index.find(pr.source_index);it!=unit_by_index.end()){
                    const auto& u=world.units[it->second];
                    pr.team=u.team;
                    if(u.hero)pr.hero=short_hero_name(u.name);
                    if(u.creep||u.tower)pr.is_attack=true;
                }
            }
            if(tgt_h!=0xffffffff){
                pr.target_index=static_cast<int>(tgt_h&0x7fff);
                if(auto it=unit_by_index.find(pr.target_index);it!=unit_by_index.end())pr.end=world.units[it->second].position;
            }
            if(eff>0x10000&&eff<0x7fffffffffff){
                uintptr_t coll=process_.value<uintptr_t>(eff+0x20);
                uintptr_t res=coll>0x10000?process_.value<uintptr_t>(coll+0x18):0;
                std::string vpcf=particle_resource_name(res);
                if(!vpcf.empty()){
                    if(vpcf.find("base_attack")!=std::string::npos||vpcf.find("ranged_creep")!=std::string::npos||vpcf.find("tower_attack")!=std::string::npos)pr.is_attack=true;
                    auto slash=vpcf.rfind('/');
                    pr.name=slash!=std::string::npos?vpcf.substr(slash+1):vpcf;
                    if(pr.name.ends_with(".vpcf"))pr.name.resize(pr.name.size()-5);
                    if(pr.hero.empty())pr.hero=extract_hero_from_vpcf(vpcf);
                }
            }
            if(!pr.is_attack)world.projectiles.push_back(std::move(pr));
        }
    }
    if(process_.read(proj+proj_linear_off_,lin_ptrs.data(),sizeof lin_ptrs)){
        for(size_t i=0;i<lin_ptrs.size();i++){
            uintptr_t p=lin_ptrs[i];
            if(p<0x10000||p>0x7fffffffffff)continue;
            std::array<unsigned char,0xA0> buf{};
            if(!process_.read(p,buf.data(),buf.size()))continue;
            int32_t handle=0;Vec3 start{},pos{},vel{};float max_dist=0;uint32_t src_h=0xffffffff;
            std::memcpy(&handle,buf.data()+0x40,4);
            std::memcpy(&start,buf.data()+0x44,sizeof start);
            std::memcpy(&pos,buf.data()+0x50,sizeof pos);
            std::memcpy(&vel,buf.data()+0x5C,sizeof vel);
            std::memcpy(&max_dist,buf.data()+0x8C,4);
            std::memcpy(&src_h,buf.data()+0x90,4);
            if(!is_valid_world_pos(pos)||!std::isfinite(vel.x)||!std::isfinite(vel.y))continue;
            float vlen=std::hypot(vel.x,vel.y);
            if(vlen<10.0f||vlen>8000.0f)continue;
            float dist=std::isfinite(max_dist)&&max_dist>60.0f&&max_dist<5000.0f?max_dist:1200.0f;
            Projectile pr;
            pr.id=handle;pr.linear=true;pr.start=is_valid_world_pos(start)?start:pos;pr.position=pos;pr.velocity=vel;pr.max_distance=dist;
            pr.end={pr.start.x+(vel.x/vlen)*dist,pr.start.y+(vel.y/vlen)*dist,pos.z};
            if(src_h!=0xffffffff){
                pr.source_index=static_cast<int>(src_h&0x7fff);
                if(auto it=unit_by_index.find(pr.source_index);it!=unit_by_index.end()){
                    const auto& u=world.units[it->second];
                    pr.team=u.team;
                    if(u.hero)pr.hero=short_hero_name(u.name);
                }
            }
            world.projectiles.push_back(std::move(pr));
        }
    }
}
World Reader::poll(){
    World world;world.pid=process_.pid;world.sequence=++sequence_;world.classes=classes_.size();
    world.camera_ready=camera_.valid();world.camera_writable=process_.writable();
    if(camera_.valid()){
        uintptr_t dp=process_.value<uintptr_t>(camera_.distance_cvar+8);
        if(dp>0x10000&&dp<0x7fffffffffff){
            float v=process_.value<float>(dp+0x58);
            if(std::isfinite(v)&&v>=200&&v<=10000)world.camera_distance_live=v;
        }
    }
    if(!alive()||!entity_global_){world.error=error_.empty()?"Dota process exited":error_;return world;}
    system_=process_.value<uintptr_t>(entity_global_);if(!system_){world.error="Waiting for a map";return world;}
    try{
        std::unordered_map<int,int> assigned_heroes;
        const auto off_magic_res=try_offset("C_DOTA_BaseNPC","m_flMagicalResistanceValue");
        const auto off_unit_state=try_offset("C_DOTA_BaseNPC","m_nUnitState64");
        const auto off_vision=try_offset("C_DOTA_BaseNPC","m_iDayTimeVisionRange");
        const auto off_hb_offset=try_offset("C_DOTA_BaseNPC","m_iHealthBarOffset");
        const auto off_abs_rot=try_offset("CGameSceneNode","m_angAbsRotation");
        const auto off_rules_ptr=try_offset("C_DOTAGamerulesProxy","m_pGameRules");
        const auto off_game_state=try_offset("C_DOTAGamerules","m_nGameState");
        const auto off_game_start=try_offset("C_DOTAGamerules","m_flGameStartTime");
        const auto off_glyph_good=try_offset("C_DOTAGamerules","m_fGoodGlyphCooldown");
        const auto off_glyph_bad=try_offset("C_DOTAGamerules","m_fBadGlyphCooldown");
        const auto off_rosh_info=try_offset("C_DOTA_DataNonSpectator","m_roshanSpawnInfo");
        const auto off_rosh_phase=try_offset("CRoshanPhaseInfo","m_eRoshanPhase");
        const auto off_rosh_start=try_offset("CRoshanPhaseInfo","m_flRoshanPhaseStartTime");
        const auto off_rosh_end=try_offset("CRoshanPhaseInfo","m_flRoshanPhaseEndTime");
        const auto off_next_rune=try_offset("C_DOTA_DataNonSpectator","m_nNextPowerRuneType");
        const auto off_next_rune_side=try_offset("C_DOTA_DataNonSpectator","m_nNextPowerRuneSpawnIndex");
        const auto off_tracked_tp=try_offset("C_DOTA_DataNonSpectator","m_vecTrackedTeleports");
        const auto off_rune_type=try_offset("C_DOTA_Item_Rune","m_iRuneType");
        if(chunk_scratch_.size()!=512*stride_)chunk_scratch_.resize(512*stride_);
        for(uint32_t chunk_number=0;chunk_number<64;chunk_number++){
            auto chunk=process_.value<uintptr_t>(system_+chunk_offset_+8*chunk_number);if(!chunk)continue;
            if(!process_.read(chunk,chunk_scratch_.data(),chunk_scratch_.size()))continue;
            const auto& identities=chunk_scratch_;
            for(uint32_t i=0;i<512;i++){
                uintptr_t address=0;uint32_t handle=0;std::memcpy(&address,identities.data()+i*stride_,8);std::memcpy(&handle,identities.data()+i*stride_+16,4);
                if(address<0x10000||(handle&0x7fff)!=(chunk_number*512+i))continue;world.identities++;
                auto title=name(chunk+i*stride_,handle);
                if(title=="dota_player_controller"){
                    auto player=process_.value<int>(address+offset("C_DOTAPlayerController","m_nPlayerID"));
                    auto assigned=process_.value<uint32_t>(address+offset("C_DOTAPlayerController","m_hAssignedHero"))&0x7fff;
                    if(player>=0&&player<64&&assigned!=0x7fff)assigned_heroes[player]=static_cast<int>(assigned);
                    if(process_.value<bool>(address+offset("CBasePlayerController","m_bIsLocalPlayerController"))){world.local_player=process_.value<int>(address+offset("C_DOTAPlayerController","m_nPlayerID"));world.local_index=process_.value<uint32_t>(address+offset("C_DOTAPlayerController","m_hAssignedHero"))&0x7fff;world.outgoing_orders=process_.value<int>(address+offset("C_DOTAPlayerController","m_nNextOutgoingOrderSequenceNumber"));world.server_orders=process_.value<int>(address+offset("C_DOTAPlayerController","m_nServerOrderSequenceNumber"));}
                    continue;
                }
                if(title=="dota_gamerules"&&off_rules_ptr){
                    uintptr_t rules=process_.value<uintptr_t>(address+*off_rules_ptr);
                    if(rules>0x10000&&rules<0x7fffffffffff){
                        if(off_game_state)world.game_state=process_.value<int>(rules+*off_game_state);
                        if(off_game_start)world.game_start_time=process_.value<float>(rules+*off_game_start);
                        if(off_glyph_good)world.radiant_glyph_cd=process_.value<float>(rules+*off_glyph_good);
                        if(off_glyph_bad)world.dire_glyph_cd=process_.value<float>(rules+*off_glyph_bad);
                    }
                    continue;
                }
                if((title=="dota_data_radiant"||title=="dota_data_dire")&&off_rosh_info&&off_rosh_phase){
                    uintptr_t info=address+*off_rosh_info;
                    int phase=process_.value<int>(info+*off_rosh_phase);
                    if(phase>=0&&phase<=4){
                        world.roshan_phase=phase;
                        if(off_rosh_start)world.roshan_phase_start=process_.value<float>(info+*off_rosh_start);
                        if(off_rosh_end)world.roshan_phase_end=process_.value<float>(info+*off_rosh_end);
                    }
                    if(off_next_rune)world.next_rune_type=process_.value<int>(address+*off_next_rune);
                    if(off_next_rune_side)world.next_rune_side=process_.value<int>(address+*off_next_rune_side);
                    if(off_tracked_tp){
                        int32_t tp_count=process_.value<int32_t>(address+*off_tracked_tp);
                        uintptr_t tp_data=process_.value<uintptr_t>(address+*off_tracked_tp+8);
                        if(tp_count>0&&tp_count<=16&&tp_data>0x10000&&tp_data<0x7fffffffffff){
                            for(int t=0;t<tp_count;t++){
                                uintptr_t elem=tp_data+static_cast<size_t>(t)*0x40;
                                float tm=process_.value<float>(elem+0x30);
                                float px=process_.value<float>(elem+0x34);
                                float py=process_.value<float>(elem+0x38);
                                bool outp=process_.value<bool>(elem+0x3C);
                                if(std::isfinite(px)&&std::isfinite(py)&&std::abs(px)<12000&&std::abs(py)<12000&&(std::abs(px)>10||std::abs(py)>10)){
                                    Teleport tp;tp.hero=-1;tp.team=(title=="dota_data_radiant"?2:3);tp.start={px,py,128};tp.end={px,py,128};tp.duration=tm;tp.outpost=outp;
                                    world.teleports.push_back(std::move(tp));
                                }
                            }
                        }
                    }
                    continue;
                }
                if(title=="npc_dota_thinker"){
                    auto node=process_.value<uintptr_t>(address+offset("C_BaseEntity","m_pGameSceneNode"));
                    Vec3 pos{};
                    if(node>0x10000&&!process_.value<bool>(node+offset("CGameSceneNode","m_bDormant"))&&
                       process_.read(node+offset("CGameSceneNode","m_vecAbsOrigin"),&pos,sizeof pos)&&
                       std::isfinite(pos.x)&&std::abs(pos.x)<20000&&std::abs(pos.y)<20000){
                        int tteam=process_.value<uint8_t>(address+offset("C_BaseEntity","m_iTeamNum"));
                        auto manager=address+offset("C_DOTA_BaseNPC","m_ModifierManager");
                        auto count=process_.value<int>(manager+16);auto data=process_.value<uintptr_t>(manager+24);
                        if(count>0&&count<32&&data>0x10000){
                            for(int j=0;j<count;j++){
                                auto mod=process_.value<uintptr_t>(data+j*8);auto type=rtti(mod);
                                if(type.empty())continue;
                                auto push_thinker=[&](const char* label,float rad){
                                    world.thinkers.push_back({static_cast<int>(chunk_number*512+i),tteam,label,pos,rad});
                                };
                                if(type.find("Sun_Strike")!=std::string::npos)push_thinker("SUN STRIKE",175);
                                else if(type.find("Kunkka_Torrent_Thinker")!=std::string::npos)push_thinker("TORRENT",225);
                                else if(type.find("LightStrikeArray_Thinker")!=std::string::npos)push_thinker("LSA STUN",250);
                                else if(type.find("Split_Earth_Thinker")!=std::string::npos)push_thinker("SPLIT EARTH",225);
                                else if(type.find("Invoker_EMP")!=std::string::npos)push_thinker("EMP",675);
                                else if(type.find("BlackHoleThinker")!=std::string::npos)push_thinker("BLACK HOLE",420);
                                else if(type.find("EarthSplitter_Thinker")!=std::string::npos)push_thinker("SPLITTER",315);
                                else if(type.find("MeteorHammer")!=std::string::npos)push_thinker("METEOR",315);
                                else if(type.find("Teleporting")!=std::string::npos){
                                    Teleport tp;tp.hero=-1;tp.team=tteam;tp.start=pos;tp.end=pos;
                                    tp.duration=process_.value<float>(mod+offset("CDOTA_Modifier_Teleporting","m_fChannelTime"));
                                    world.teleports.push_back(std::move(tp));
                                }
                            }
                        }
                    }
                    continue;
                }
                if(title=="dota_item_rune"&&off_rune_type){
                    auto node=process_.value<uintptr_t>(address+offset("C_BaseEntity","m_pGameSceneNode"));
                    Rune rune;rune.index=static_cast<int>(chunk_number*512+i);
                    rune.type=process_.value<int>(address+*off_rune_type);
                    if(node>0x10000&&!process_.value<bool>(node+offset("CGameSceneNode","m_bDormant"))&&
                       process_.read(node+offset("CGameSceneNode","m_vecAbsOrigin"),&rune.position,sizeof rune.position)&&
                       std::isfinite(rune.position.x)&&std::abs(rune.position.x)<30000&&std::abs(rune.position.y)<30000){
                        world.runes.push_back(rune);
                    }
                    continue;
                }
                if(!title.starts_with("npc_dota_"))continue;
                int team=process_.value<uint8_t>(address+offset("C_BaseEntity","m_iTeamNum"));
                if(team<2||team>4)continue;
                bool hero=title.starts_with("npc_dota_hero_")&&team!=4;
                bool roshan=title=="npc_dota_roshan";
                bool creep=title.starts_with("npc_dota_creep_")||title.starts_with("npc_dota_neutral_")||roshan;
                bool ward=title.find("ward")!=std::string::npos;
                bool tower=title=="npc_dota_tower"||title.find("_tower")!=std::string::npos;
                if(!hero&&!creep&&!ward&&!tower)continue;
                Unit unit;unit.handle=handle;unit.index=static_cast<int>(chunk_number*512+i);unit.name=title;unit.team=team;unit.hero=hero;unit.creep=creep;unit.ward=ward;unit.tower=tower;unit.roshan=roshan;unit.neutral=team==4;
                unit.health=process_.value<int>(address+offset("C_BaseEntity","m_iHealth"));unit.max_health=process_.value<int>(address+offset("C_BaseEntity","m_iMaxHealth"));
                if(unit.max_health<1||unit.max_health>1000000||unit.health<0||unit.health>unit.max_health*2)continue;
                unit.alive=unit.health>0&&process_.value<uint8_t>(address+offset("C_BaseEntity","m_lifeState"))==0;
                auto node=process_.value<uintptr_t>(address+offset("C_BaseEntity","m_pGameSceneNode"));
                unit.node_address=node;
                if(!process_.read(node+offset("CGameSceneNode","m_vecAbsOrigin"),&unit.position,sizeof unit.position))continue;
                if(!std::isfinite(unit.position.x)||!std::isfinite(unit.position.y)||std::abs(unit.position.x)>30000||std::abs(unit.position.y)>30000)continue;
                if(off_abs_rot){float rot[3]{};if(process_.read(node+*off_abs_rot,rot,sizeof rot)&&std::isfinite(rot[1]))unit.facing_yaw=rot[1];}
                if(off_hb_offset){int hb=process_.value<int>(address+*off_hb_offset);if(hb>50&&hb<600)unit.healthbar_offset=hb;}
                unit.dormant=process_.value<bool>(node+offset("CGameSceneNode","m_bDormant"));
                unit.mana=process_.value<float>(address+offset("C_DOTA_BaseNPC","m_flMana"));unit.max_mana=process_.value<float>(address+offset("C_DOTA_BaseNPC","m_flMaxMana"));
                unit.level=process_.value<int>(address+offset("C_DOTA_BaseNPC","m_iCurrentLevel"));
                unit.armor=process_.value<float>(address+offset("C_DOTA_BaseNPC","m_flPhysicalArmorValue"));
                if(off_magic_res){float mr=process_.value<float>(address+*off_magic_res);if(std::isfinite(mr)&&mr>=-100&&mr<=100)unit.magic_resist=mr;}
                if(off_unit_state)unit.unit_state=process_.value<uint64_t>(address+*off_unit_state);
                if(off_vision){int vr=process_.value<int>(address+*off_vision);if(vr>0&&vr<5000)unit.vision_range=static_cast<float>(vr);}
                unit.health_regen=process_.value<float>(address+offset("C_DOTA_BaseNPC","m_flHealthRegen"));
                unit.damage_min=static_cast<float>(process_.value<int>(address+offset("C_DOTA_BaseNPC","m_iDamageMin"))+process_.value<int>(address+offset("C_DOTA_BaseNPC","m_iDamageBonus")));
                unit.damage_max=static_cast<float>(process_.value<int>(address+offset("C_DOTA_BaseNPC","m_iDamageMax"))+process_.value<int>(address+offset("C_DOTA_BaseNPC","m_iDamageBonus")));
                unit.attack_range=static_cast<float>(process_.value<int>(address+offset("C_DOTA_BaseNPC","m_iAttackRange")));
                unit.base_attack_time=process_.value<float>(address+offset("C_DOTA_BaseNPC","m_flBaseAttackTime"));
                unit.attack_speed=static_cast<float>(process_.value<int>(address+offset("C_DOTA_BaseNPC","m_iBaseAttackSpeed")));
                unit.move_speed=static_cast<float>(process_.value<int>(address+offset("C_DOTA_BaseNPC","m_iMoveSpeed")));
                unit.hull=process_.value<float>(address+offset("C_DOTA_BaseNPC","m_flHullRadius"));
                unit.ranged=process_.value<int>(address+offset("C_DOTA_BaseNPC","m_iAttackCapabilities"))==2;
                unit.last_attack=process_.value<float>(address+offset("C_DOTA_BaseNPC","m_flLastAttackTime"));unit.simulation_time=process_.value<float>(address+offset("C_BaseEntity","m_flSimulationTime"));
                if(hero||ward){
                    auto manager=address+offset("C_DOTA_BaseNPC","m_ModifierManager");
                    auto count=process_.value<int>(manager+16);auto data=process_.value<uintptr_t>(manager+24);
                    if(count>=0&&count<128)for(int j=0;j<count;j++){
                        auto modifier=process_.value<uintptr_t>(data+j*8);auto type=rtti(modifier);if(type.empty())continue;
                        unit.modifiers.push_back(type);
                        if(type==".?AVCDOTA_Modifier_Illusion@@")unit.illusion=true;
                        if(type.find("TrueSight")!=std::string::npos)unit.true_sight=true;
                        if(type==".?AVCDOTA_Modifier_Smoke_Of_Deceit@@")unit.smoked=true;
                        if(type==".?AVCDOTA_Modifier_Black_King_Bar_Immune@@")unit.bkb=true;
                        if(type.find("Sniper_Assassinate")!=std::string::npos)unit.assassinated=true;
                        if(type.find("ChargeOfDarkness")!=std::string::npos||type.find("Charge_Of_Darkness")!=std::string::npos)unit.charged=true;
                        if(hero&&type==".?AVCDOTA_Modifier_Teleporting@@"){
                            Teleport tp;tp.hero=unit.index;tp.team=unit.team;tp.hero_name=unit.name;
                            tp.start=process_.value<Vec3>(modifier+offset("CDOTA_Modifier_Teleporting","m_vStart"));
                            tp.end=process_.value<Vec3>(modifier+offset("CDOTA_Modifier_Teleporting","m_vEnd"));
                            tp.duration=process_.value<float>(modifier+offset("CDOTA_Modifier_Teleporting","m_fChannelTime"));
                            if(std::isfinite(tp.end.x)&&std::isfinite(tp.end.y)&&std::abs(tp.end.x)<30000&&std::abs(tp.end.y)<30000){world.teleports.push_back(std::move(tp));unit.channeling=true;}
                        }
                    }
                }
                if(hero){
                    unit.player=process_.value<int>(address+offset("C_DOTA_BaseNPC_Hero","m_iPlayerID"));unit.illusion=unit.illusion||process_.value<bool>(address+offset("C_DOTA_BaseNPC","m_bIsIllusion"));
                    unit.attack_speed+=process_.value<float>(address+offset("C_DOTA_BaseNPC_Hero","m_flAgilityTotal"));
                    auto items=vector_handles(address+offset("C_DOTA_BaseNPC","m_Inventory")+offset("C_DOTA_UnitInventory","m_hItems"),32,true);
                    for(size_t slot=0;slot<items.size();slot++){auto item=ability(items[slot],static_cast<int>(slot),true);if(item.index>=0)unit.items.push_back(std::move(item));}
                    auto abilities=vector_handles(address+offset("C_DOTA_BaseNPC","m_vecAbilities"),64);
                    for(size_t slot=0;slot<abilities.size();slot++){
                        auto ab=ability(abilities[slot],static_cast<int>(slot),false);
                        if(ab.index>=0){
                            if(ab.casting&&unit.casting_ability.empty()){unit.casting_ability=ab.name;unit.casting_start=ab.channel_start>.1f?ab.channel_start:ab.cast_start;}
                            unit.abilities.push_back(std::move(ab));
                        }
                    }
                }
                world.units.push_back(std::move(unit));
            }
        }
        std::unordered_map<int,size_t> unit_by_index;
        unit_by_index.reserve(world.units.size());
        for(size_t idx=0;idx<world.units.size();idx++){
            auto& unit=world.units[idx];
            unit_by_index[unit.index]=idx;
            if(unit.index==world.local_index)world.local_team=unit.team;
            if(unit.hero){auto assigned=assigned_heroes.find(unit.player);if(assigned!=assigned_heroes.end()&&assigned->second!=unit.index)unit.secondary=true;}
        }
        poll_particles(world,unit_by_index);
        poll_projectiles(world,unit_by_index);
        if(matrix_address_&&process_.read(matrix_address_,world.matrix.data(),sizeof world.matrix)){
            world.matrix_valid=std::all_of(world.matrix.begin(),world.matrix.end(),[](float value){return std::isfinite(value)&&std::abs(value)<10000000;})&&std::abs(world.matrix[0])>.001f&&std::abs(world.matrix[0])<10&&std::abs(world.matrix[5])>.001f&&(std::abs(world.matrix[13])+std::abs(world.matrix[14]))>.01f;
        }
        world.ready=true;
    }catch(const std::exception& e){world.error=e.what();}
    return world;
}
float distance(const Vec3& a,const Vec3& b){return std::hypot(a.x-b.x,a.y-b.y);}
bool project(const World& world,const Vec3& p,float width,float height,float& x,float& y){
    if(!world.matrix_valid)return false;const auto& m=world.matrix;
    float w=m[12]*p.x+m[13]*p.y+m[14]*p.z+m[15];if(w<.01f)return false;
    x=(1+(m[0]*p.x+m[1]*p.y+m[2]*p.z+m[3])/w)*width*.5f;
    y=(1-(m[4]*p.x+m[5]*p.y+m[6]*p.z+m[7])/w)*height*.5f;
    return std::isfinite(x)&&std::isfinite(y)&&x>=0&&y>=0&&x<width&&y<height;
}
bool project_unclipped(const World& world,const Vec3& p,float width,float height,float& x,float& y){
    if(!world.matrix_valid)return false;const auto& m=world.matrix;
    float w=m[12]*p.x+m[13]*p.y+m[14]*p.z+m[15];if(w<.01f)return false;
    x=(1+(m[0]*p.x+m[1]*p.y+m[2]*p.z+m[3])/w)*width*.5f;
    y=(1-(m[4]*p.x+m[5]*p.y+m[6]*p.z+m[7])/w)*height*.5f;
    return std::isfinite(x)&&std::isfinite(y)&&x>-width*1.5f&&x<width*2.5f&&y>-height*1.5f&&y<height*2.5f;
}
nlohmann::json to_json(const World& world){
    using Json=nlohmann::json;Json result{{"pid",world.pid},{"ready",world.ready},{"error",world.error},{"sequence",world.sequence},{"local_index",world.local_index},{"local_player",world.local_player},{"local_team",world.local_team},{"outgoing_orders",world.outgoing_orders},{"server_orders",world.server_orders},{"identities",world.identities},{"classes",world.classes},{"matrix_valid",world.matrix_valid},{"camera_ready",world.camera_ready},{"camera_writable",world.camera_writable},{"camera_distance_live",world.camera_distance_live},{"particle_manager_ready",world.particle_manager_ready},{"projectile_manager_ready",world.projectile_manager_ready},{"live_particles",world.live_particles},{"roshan_phase",world.roshan_phase},{"heroes",Json::array()},{"wards",Json::array()},{"runes",Json::array()},{"teleports",Json::array()},{"fog_events",Json::array()},{"projectiles",Json::array()}};
    int creeps=0,towers=0;
    for(const auto& unit:world.units){
        if(unit.creep)creeps++;
        if(unit.tower)towers++;
        if(unit.ward){result["wards"].push_back({{"index",unit.index},{"name",unit.name},{"team",unit.team},{"alive",unit.alive},{"dormant",unit.dormant},{"true_sight",unit.true_sight},{"health",unit.health},{"position",{unit.position.x,unit.position.y,unit.position.z}}});continue;}
        if(!unit.hero)continue;
        Json hero{{"index",unit.index},{"name",unit.name},{"health",unit.health},{"max_health",unit.max_health},{"mana",unit.mana},{"level",unit.level},{"player",unit.player},{"team",unit.team},{"position",{unit.position.x,unit.position.y,unit.position.z}},{"damage_min",unit.damage_min},{"armor",unit.armor},{"magic_resist",unit.magic_resist},{"unit_state",unit.unit_state},{"true_sight",unit.true_sight},{"dormant",unit.dormant},{"alive",unit.alive},{"illusion",unit.illusion},{"attack_speed",unit.attack_speed},{"base_attack_time",unit.base_attack_time},{"ranged",unit.ranged},{"items",Json::array()},{"abilities",Json::array()}};
        hero["secondary"]=unit.secondary;
        for(const auto& item:unit.items)hero["items"].push_back({{"name",item.name},{"slot",item.slot},{"cooldown",item.cooldown},{"charges",item.charges},{"mana_cost",item.mana_cost}});
        for(const auto& ability:unit.abilities)hero["abilities"].push_back({{"name",ability.name},{"level",ability.level},{"cooldown",ability.cooldown},{"casting",ability.casting}});
        result["heroes"].push_back(std::move(hero));
    }
    result["creeps"]=creeps;result["towers"]=towers;
    for(const auto& r:world.runes)result["runes"].push_back({{"index",r.index},{"type",r.type},{"position",{r.position.x,r.position.y,r.position.z}}});
    for(const auto& tp:world.teleports)result["teleports"].push_back({{"hero",tp.hero},{"hero_name",tp.hero_name},{"start",{tp.start.x,tp.start.y,tp.start.z}},{"end",{tp.end.x,tp.end.y,tp.end.z}},{"duration",tp.duration},{"from_particle",tp.from_particle}});
    for(const auto& ev:world.fog_events)result["fog_events"].push_back({{"id",ev.id},{"kind",ev.kind},{"hero",ev.hero},{"label",ev.label},{"in_fog",ev.in_fog},{"pos",{ev.position.x,ev.position.y,ev.position.z}}});
    for(const auto& pr:world.projectiles)result["projectiles"].push_back({{"id",pr.id},{"linear",pr.linear},{"hero",pr.hero},{"name",pr.name},{"pos",{pr.position.x,pr.position.y,pr.position.z}},{"end",{pr.end.x,pr.end.y,pr.end.z}}});
    return result;
}
}
