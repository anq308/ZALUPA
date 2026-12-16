#include "dashboard.hpp"
#include "ui.hpp"
#include <shellapi.h>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <vector>

namespace dx {
namespace {
const char* page_icons[]{ui::home,ui::bolt,ui::bag,ui::code,ui::plug,ui::gear,ui::hero,ui::globe,ui::sliders};
bool nav_button(const char* id,const char* icon,const char* title,bool selected,ImVec2 size) {
    ImGui::PushID(id);
    auto p=ImGui::GetCursorScreenPos();
    bool click=ImGui::InvisibleButton("nav",size);
    auto* dl=ImGui::GetWindowDrawList();
    if (selected || ImGui::IsItemHovered()) dl->AddRectFilled(p,ImVec2(p.x+size.x,p.y+size.y),selected?IM_COL32(32,24,29,255):IM_COL32(26,29,36,255),7);
    if (selected) dl->AddRectFilled(ImVec2(p.x,p.y+8),ImVec2(p.x+3,p.y+size.y-8),ui::red,2);
    auto icon_size=ImGui::CalcTextSize(icon);
    if (title) {
        dl->AddText(ImVec2(p.x+14+(16-icon_size.x)*.5f,p.y+(size.y-icon_size.y)*.5f),selected?ui::red:ui::muted,icon);
        dl->PushClipRect(p,ImVec2(p.x+size.x-8,p.y+size.y),true);
        auto ts=ImGui::CalcTextSize(title);
        dl->AddText(ImVec2(p.x+40,p.y+(size.y-ts.y)*.5f),selected?ui::white:ui::muted,title);
        dl->PopClipRect();
    } else {
        dl->AddText(ImVec2(p.x+(size.x-icon_size.x)*.5f,p.y+(size.y-icon_size.y)*.5f),selected?ui::red:ui::muted,icon);
    }
    ImGui::PopID(); return click;
}
void empty_state(const char* icon,const char* title,const char* description) {
    ImGui::Dummy(ImVec2(0,18));
    ui::label(icon,ui::red,ui::heading);
    ui::label(title,ui::white,ui::bold);
    ui::wrapped(description);
    ImGui::Dummy(ImVec2(0,16));
}
std::string short_hero(std::string name) {
    constexpr std::string_view prefix="npc_dota_hero_";
    if (name.starts_with(prefix)) name.erase(0,prefix.size());
    return name;
}
int slot_number(const std::string& key) {
    auto position=key.find_first_of("0123456789");
    if (position==std::string::npos) return 999;
    try { return std::stoi(key.substr(position)); } catch (...) { return 999; }
}
}
Dashboard::Dashboard(const std::filesystem::path& root,Settings& settings,StateStore& store,GsiServer& server,HWND window,ID3D11Device* device)
    :root_(root),settings_(settings),store_(store),server_(server),window_(window),assets_(device,root),proposed_port_(settings.port) {
    for (const auto* path:{"D:/steam/steamapps/common/dota 2 beta","D:/SteamLibrary/steamapps/common/dota 2 beta","C:/Program Files (x86)/Steam/steamapps/common/dota 2 beta"})
        if (std::filesystem::exists(std::filesystem::path(path)/"game/bin/win64/dota2.exe")) { std::snprintf(dota_path_,sizeof dota_path_,"%s",path); break; }
    scripts_.reload(root_/"modules",settings_.modules);
    std::ifstream item_data(root_/"assets/data/items.json");
    if(item_data){auto parsed=Json::parse(item_data,nullptr,false);if(parsed.is_object())item_names_=std::move(parsed);}
    std::ifstream hero_data(root_/"assets/data/heroes.json");
    if(hero_data){auto data=Json::parse(hero_data,nullptr,false);if(data.is_object())for(const auto& hero:data)if(hero.is_object())hero_catalog_.emplace_back(hero.value("name",std::string()),hero.value("localized_name",std::string()));}
    std::sort(hero_catalog_.begin(),hero_catalog_.end(),[](const auto& a,const auto& b){return a.second<b.second;});
    std::ifstream ab_data(root_/"assets/data/hero_abilities.json");
    if(ab_data){
        auto data=Json::parse(ab_data,nullptr,false);
        if(data.is_object())for(auto it=data.begin();it!=data.end();++it){
            if(!it.value().is_object()||!it.value().contains("abilities")||!it.value()["abilities"].is_array())continue;
            std::array<std::string,6> slots{};
            const auto& arr=it.value()["abilities"];
            std::vector<std::string> raw;
            for(const auto& v:arr)if(v.is_string())raw.push_back(v.get<std::string>());
            if(raw.size()>=6){
                for(size_t i=0;i<6;i++)if(raw[i]!="generic_hidden")slots[i]=raw[i];
            }else{
                for(size_t i=0;i<raw.size()&&i<5;i++)if(raw[i]!="generic_hidden")slots[i]=raw[i];
                if(!raw.empty()&&raw.size()<=5&&raw.back()!="generic_hidden"){slots[5]=raw.back();if(raw.size()-1<5)slots[raw.size()-1].clear();}
            }
            hero_abilities_.emplace(it.key(),slots);
        }
    }
    game_.configure(game::read_config(settings_.game));
}
const char* Dashboard::tr(const char* ru,const char* en,const char* zh) const { return settings_.language=="en"?en:settings_.language=="zh"?zh:ru; }
const char* Dashboard::page_title(int page) const {
    switch (page) {
    case 0:return tr("Обзор","Overview","概览");
    case 1:return tr("Способности","Abilities","技能");
    case 2:return tr("Инвентарь","Inventory","物品栏");
    case 3:return tr("Модули","Modules","模块");
    case 4:return tr("Подключение","Connection","连接");
    case 6:return tr("Герои","Heroes","英雄");
    case 7:return tr("Карта и ТП","Map & teleports","地图与传送");
    case 8:return tr("Автоматизация","Automation","自动操作");
    default:return tr("Настройки","Settings","设置");
    }
}
void Dashboard::notify(const char* ru,const char* en,const char* zh) { message_={ru,en,zh}; message_time_=Clock::now(); }
void Dashboard::failure(const std::exception& e) { message_={e.what(),e.what(),e.what()};message_time_=Clock::now(); }
void Dashboard::persist() { try { settings_.save(root_/"settings.json"); }catch(const std::exception& e){failure(e);} }
void Dashboard::reload() {
    try { scripts_.reload(root_/"modules",settings_.modules);notify("Модули перезагружены","Modules reloaded","模块已重新加载"); }
    catch(const std::exception& e){failure(e);}
}
void Dashboard::icon(const std::string& kind,const std::string& name,ImVec2 size,const char* fallback) {
    auto p=ImGui::GetCursorScreenPos();auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(p,ImVec2(p.x+size.x,p.y+size.y),IM_COL32(30,34,42,255),7);
    auto* texture=assets_.get(kind,name);
    bool cropped=kind=="heroes"&&std::abs(size.x-size.y)<2.0f;
    if (!texture&&kind=="hero_icons") { texture=assets_.get("heroes",name); cropped=true; }
    else if (!texture&&kind=="heroes") { texture=assets_.get("hero_icons",name); cropped=false; }
    if (texture) {
        auto uv0=cropped?ImVec2(.22f,0):ImVec2(0,0);
        auto uv1=cropped?ImVec2(.78f,1):ImVec2(1,1);
        dl->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(texture)),p,ImVec2(p.x+size.x,p.y+size.y),uv0,uv1,IM_COL32_WHITE,7);
    } else {
        auto extent=ImGui::CalcTextSize(fallback);
        dl->AddText(ImVec2(p.x+(size.x-extent.x)/2,p.y+(size.y-extent.y)/2),ui::muted,fallback);
    }
    dl->AddRect(p,ImVec2(p.x+size.x,p.y+size.y),ui::border,7);
    ImGui::Dummy(size);
}
std::string Dashboard::hero_ability_name(const game::World& world,const std::string& hero,const std::string& slot_key)const{
    int idx=-1;
    if(slot_key=="Q")idx=0;else if(slot_key=="W")idx=1;else if(slot_key=="E")idx=2;
    else if(slot_key=="D")idx=3;else if(slot_key=="F")idx=4;else if(slot_key=="R")idx=5;
    if(idx<0)return {};
    for(const auto& unit:world.units){
        if(unit.index==world.local_index&&unit.name==hero&&!unit.abilities.empty()){
            std::vector<std::string> vis;
            for(const auto& ab:unit.abilities){
                if(ab.hidden||ab.name.empty()||ab.name=="generic_hidden"||ab.name.starts_with("special_bonus")||
                   ab.name.starts_with("ability_lamp")||ab.name.starts_with("ability_capture")||
                   ab.name.starts_with("ability_pluck")||ab.name.starts_with("plus_"))continue;
                vis.push_back(ab.name);
            }
            if(idx==5&&!vis.empty())return vis.back();
            if(idx<static_cast<int>(vis.size()))return vis[idx];
        }
    }
    if(auto it=hero_abilities_.find(hero);it!=hero_abilities_.end())return it->second[idx];
    return {};
}
std::string Dashboard::hero_item_name(const game::World& world,int slot_index)const{
    if(slot_index<0||slot_index>5)return {};
    for(const auto& unit:world.units){
        if(unit.index==world.local_index){
            for(const auto& item:unit.items)if(item.slot==slot_index&&!item.name.empty()){
                return item.name.starts_with("item_")?item.name.substr(5):item.name;
            }
            break;
        }
    }
    static constexpr const char* defaults[6]{"blink","black_king_bar","orchid","sheepstick","dagon_5","refresher"};
    return defaults[slot_index];
}
void Dashboard::topbar(float width,float left) {
    auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0,0),ImVec2(width,54),ui::rail);
    dl->AddLine(ImVec2(0,54),ImVec2(width,54),ui::border);
    // Umbrella-inspired crimson geometric emblem in the left rail
    ImVec2 c(29,27);
    dl->AddCircleFilled(c,15,ui::red,8);
    dl->AddLine(ImVec2(c.x-9,c.y),ImVec2(c.x+9,c.y),ui::white,2.2f);
    dl->AddLine(ImVec2(c.x,c.y-9),ImVec2(c.x,c.y+9),ui::white,2.2f);
    dl->AddCircleFilled(c,4,ui::white,12);
    dl->AddCircleFilled(c,2,ui::red,12);
    ImGui::SetCursorPos(ImVec2(72,17));ui::label("DOTKAXE",ui::white,ui::bold);
    ImGui::SameLine(0,6);ui::label("0.4",ui::red,ui::caption);
    // Clean breadcrumb matching Umbrella layout
    ImGui::SetCursorPos(ImVec2(left+22,17));
    auto world_crumb=game_.snapshot();
    std::string live_hero_name;
    for(const auto& u:world_crumb.units)if(u.index==world_crumb.local_index){live_hero_name=u.name;break;}
    if(page_==8&&feature_tab_==1&&!combo_hero_.empty()){
        ui::label(tr("Список героев  /","Hero List  /","英雄列表  /"),ui::muted);
        ImGui::SameLine(0,8);
        ui::label(ui::humanize(combo_hero_).c_str(),ui::red,ui::bold);
    }else if(page_==8&&!live_hero_name.empty()){
        ui::label(tr("Автоматизация  /","Automation  /","自动操作  /"),ui::muted);
        ImGui::SameLine(0,8);
        ui::label(ui::humanize(live_hero_name).c_str(),ui::red,ui::bold);
    }else{
        ui::label("Dota 2  /",ui::muted);
        ImGui::SameLine(0,8);
        ui::label(page_title(page_),ui::red,ui::bold);
    }
    // Right-aligned search box on searchable pages
    if(page_==1||page_==2||page_==3||page_==6){
        ImGui::SetCursorPos(ImVec2(width-456,12));ImGui::SetNextItemWidth(196);
        if(ImGui::IsKeyDown(ImGuiMod_Ctrl)&&ImGui::IsKeyPressed(ImGuiKey_F,false))ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##search",tr("Поиск...","Search...","搜索..."),search_,sizeof search_);
    }
    ImGui::SetCursorPos(ImVec2(width-246,12));
    ImGui::SetNextItemWidth(92);
    if (ImGui::BeginCombo("##language",settings_.language=="ru"?"RU":settings_.language=="en"?"EN":"中文",ImGuiComboFlags_HeightSmall)) {
        const char* codes[]{"ru","en","zh"};const char* names[]{"Русский","English","简体中文"};
        for(int i=0;i<3;i++)if(ImGui::Selectable(names[i],settings_.language==codes[i])){settings_.language=codes[i];persist();}
        ImGui::EndCombo();
    }
    ImGui::SetCursorPos(ImVec2(width-136,12));
    if(ui::button("min",ui::minus,ImVec2(32,30)))ShowWindow(window_,SW_MINIMIZE);
    ImGui::SameLine(0,6);
    if(ui::button("max",ui::expand,ImVec2(32,30)))ShowWindow(window_,IsZoomed(window_)?SW_RESTORE:SW_MAXIMIZE);
    ImGui::SameLine(0,6);
    if(ui::button("close",ui::close,ImVec2(32,30)))PostMessageW(window_,WM_CLOSE,0,0);
}
void Dashboard::navigation(const Snapshot& snapshot,float rail_width,float sidebar_width,float height) {
    auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0,54),ImVec2(rail_width,height),ui::rail);
    dl->AddRectFilled(ImVec2(rail_width,54),ImVec2(rail_width+sidebar_width,height),ui::sidebar);
    dl->AddLine(ImVec2(rail_width,54),ImVec2(rail_width,height),ui::border);
    dl->AddLine(ImVec2(rail_width+sidebar_width,54),ImVec2(rail_width+sidebar_width,height),ui::border);
    const int rail_pages[]{8,6,7,0,1,2,3,4,5};
    for(int i=0;i<9;i++) {
        int page=rail_pages[i];
        float y=page==5?height-56:68.0f+static_cast<float>(i)*48;
        ImGui::SetCursorPos(ImVec2(6,y));
        if(nav_button(("rail"+std::to_string(page)).c_str(),page_icons[page],nullptr,page_==page,ImVec2(46,40))){page_=page;search_[0]=0;}
        if(ImGui::IsItemHovered()){ImGui::BeginTooltip();ImGui::TextUnformatted(page_title(page));ImGui::EndTooltip();}
    }
    // Context sidebar top: Active Hero Pill (Umbrella style)
    auto world=game_.snapshot();
    std::string active_hero;
    for(const auto& u:world.units)if(u.index==world.local_index){active_hero=u.name;break;}
    if(active_hero.empty()){auto gsi_hero=object(snapshot.state,"hero");active_hero=text(gsi_hero,"name","");}
    if(active_hero.empty()||active_hero=="--")active_hero=combo_hero_;
    std::string active_short=short_hero(active_hero);
    ImGui::SetCursorPos(ImVec2(rail_width+14,66));
    ui::label(tr("ГЕРОЙ","ACTIVE HERO","当前英雄"),ui::muted,ui::caption);
    ImGui::SetCursorPos(ImVec2(rail_width+10,88));
    auto hp=ImGui::GetCursorScreenPos();
    dl->AddRectFilled(hp,ImVec2(hp.x+sidebar_width-20,hp.y+42),IM_COL32(28,23,28,255),7);
    dl->AddRectFilled(ImVec2(hp.x,hp.y+7),ImVec2(hp.x+3,hp.y+35),ui::red,2);
    ImGui::SetCursorPos(ImVec2(rail_width+18,94));
    icon("hero_icons",active_short,ImVec2(30,30),ui::hero);
    ImGui::SameLine(0,10);
    ImGui::BeginGroup();
    ui::label(ui::humanize(active_hero).c_str(),ui::red,ui::bold);
    ui::label(world.local_index>=0?tr("В матче","In match","比赛中"):snapshot.live()?tr("GSI активен","GSI active","GSI 已连接"):tr("Профиль героя","Hero profile","英雄配置"),ui::muted,ui::caption);
    ImGui::EndGroup();
    // Compact primary navigation
    const int menu_pages[]{8,6,7,0,1,2,3,4,5};
    float nav_y=142.0f;
    for(int i=0;i<9;i++) {
        int page=menu_pages[i];
        ImGui::SetCursorPos(ImVec2(rail_width+10,nav_y+static_cast<float>(i)*33));
        if(nav_button(("nav"+std::to_string(page)).c_str(),page_icons[page],page_title(page),page_==page,ImVec2(sidebar_width-20,30))){page_=page;search_[0]=0;}
    }
    // Scrollable Hero List with real mini-icons (Umbrella style!)
    float list_top=nav_y+9*33.0f+10.0f;
    float footer_h=54.0f;
    if(height-list_top-footer_h>110.0f){
        dl->AddLine(ImVec2(rail_width+12,list_top-4),ImVec2(rail_width+sidebar_width-12,list_top-4),ui::border);
        ImGui::SetCursorPos(ImVec2(rail_width+14,list_top+2));
        ui::label(tr("СПИСОК ГЕРОЕВ","HERO LIST","英雄列表"),ui::muted,ui::caption);
        ImGui::SetCursorPos(ImVec2(rail_width+10,list_top+22));
        ImGui::SetNextItemWidth(sidebar_width-20);
        ImGui::InputTextWithHint("##sidebar_hero_filter",tr("Найти героя...","Filter hero...","筛选英雄..."),sidebar_hero_filter_,sizeof sidebar_hero_filter_);
        ImGui::SetCursorPos(ImVec2(rail_width+8,list_top+56));
        ImGui::BeginChild("sidebar_hero_list",ImVec2(sidebar_width-16,height-list_top-56-footer_h),ImGuiChildFlags_None,ImGuiWindowFlags_NoBackground);
        for(const auto& [key,label_text]:hero_catalog_){
            if(!ui::matches(label_text+" "+key,sidebar_hero_filter_))continue;
            bool selected=(combo_hero_==key);
            ImGui::PushID(key.c_str());
            auto row_p=ImGui::GetCursorScreenPos();
            float rw=ImGui::GetContentRegionAvail().x;
            if(ImGui::InvisibleButton("h",ImVec2(rw,30))){
                combo_hero_=key;
                page_=8;
                feature_tab_=1;
                select_feature_tab_=true;
            }
            bool hov=ImGui::IsItemHovered();
            auto* rdl=ImGui::GetWindowDrawList();
            if(selected||hov)rdl->AddRectFilled(row_p,ImVec2(row_p.x+rw,row_p.y+30),selected?IM_COL32(34,24,29,255):IM_COL32(25,28,35,255),6);
            if(selected)rdl->AddRectFilled(ImVec2(row_p.x,row_p.y+5),ImVec2(row_p.x+2.5f,row_p.y+25),ui::red,2);
            auto hshort=short_hero(key);
            auto* tex=assets_.get("hero_icons",hshort);
            if(tex)rdl->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)),ImVec2(row_p.x+8,row_p.y+4),ImVec2(row_p.x+30,row_p.y+26),ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,4);
            else rdl->AddRectFilled(ImVec2(row_p.x+8,row_p.y+4),ImVec2(row_p.x+30,row_p.y+26),IM_COL32(32,36,44,255),4);
            rdl->PushClipRect(row_p,ImVec2(row_p.x+rw-6,row_p.y+30),true);
            auto ts=ImGui::CalcTextSize(label_text.c_str());
            rdl->AddText(ImVec2(row_p.x+38,row_p.y+(30-ts.y)*.5f),selected?ui::red:(hov?ui::white:ui::muted),label_text.c_str());
            rdl->PopClipRect();
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    dl->AddLine(ImVec2(rail_width,height-footer_h),ImVec2(rail_width+sidebar_width,height-footer_h),ui::border);
    ImGui::SetCursorPos(ImVec2(rail_width+16,height-44));ui::label("DOTKAXE  0.4",ui::white,ui::caption);
    ImGui::SetCursorPos(ImVec2(rail_width+16,height-24));ui::label(tr("F8  Скрыть меню","F8  Toggle menu","F8  显示/隐藏"),ui::muted,ui::caption);
}
void Dashboard::hero_card(const Snapshot& snapshot) {
    auto hero=object(snapshot.state,"hero");
    auto width=ImGui::GetContentRegionAvail().x;
    ui::begin_card("hero_banner",ImVec2(0,width>730?156.0f:190.0f));
    icon("heroes",short_hero(text(hero,"name","")),ImVec2(88,88),ui::hero);
    ImGui::SameLine(0,18);
    ImGui::BeginGroup();
    ui::label(tr("ВАШ ГЕРОЙ","YOUR HERO","你的英雄"),ui::muted);
    ui::label(ui::humanize(text(hero,"name")).c_str(),ui::white,ui::heading);
    std::string level=std::string(tr("Уровень ","Level ","等级 "))+text(hero,"level");
    ui::label(level.c_str(),ui::muted);
    ImGui::EndGroup();
    float bar_x=width>730?width*.55f:142;
    for(int i=0;i<2;i++) {
        const char* key=i?"mana":"health";const char* maxkey=i?"max_mana":"max_health";
        auto value=number(hero,key,-1),maximum=number(hero,maxkey,-1);
        float bar_y=width>730?30.0f+static_cast<float>(i)*56:104.0f+static_cast<float>(i)*38;
        const float bw=width-bar_x-38;
        ImGui::SetCursorPos(ImVec2(bar_x,bar_y));
        ui::label(i?tr("Мана","Mana","魔法值"):tr("Здоровье","Health","生命值"),ui::muted);
        std::string amount=value<0||maximum<=0?"--":std::to_string(static_cast<int>(value))+" / "+std::to_string(static_cast<int>(maximum));
        ImGui::SameLine(bar_x+bw-ImGui::CalcTextSize(amount.c_str()).x);ui::label(amount.c_str());
        ImGui::SetCursorPos(ImVec2(bar_x,bar_y+24));
        auto p=ImGui::GetCursorScreenPos();auto* dl=ImGui::GetWindowDrawList();
        dl->AddRectFilled(p,ImVec2(p.x+bw,p.y+8),IM_COL32(42,47,57,255),4);
        if(value>=0&&maximum>0)dl->AddRectFilled(p,ImVec2(p.x+bw*static_cast<float>(std::clamp(value/maximum,0.0,1.0)),p.y+8),i?IM_COL32(78,142,233,255):ui::green,4);
    }
    ui::end_card();
}
void Dashboard::overview(const Snapshot& snapshot) {
    hero_card(snapshot);
    auto map=object(snapshot.state,"map"),player=object(snapshot.state,"player");
    float width=ImGui::GetContentRegionAvail().x;
    float tile=(width-24)/3;
    const char* labels[]{tr("Время матча","Match time","比赛时间"),tr("Золото","Gold","金钱"),tr("У / С / П","K / D / A","击杀 / 死亡 / 助攻")};
    const char* icons[]{ui::clock,ui::coins,ui::chart};
    std::string values[]{map.contains("clock_time")?game_time(static_cast<int>(number(map,"clock_time"))):"--",text(player,"gold"),text(player,"kills")+" / "+text(player,"deaths")+" / "+text(player,"assists")};
    for(int i=0;i<3;i++){
        if(i)ImGui::SameLine(0,12);
        ui::begin_card(("stat"+std::to_string(i)).c_str(),ImVec2(tile,108));
        ui::label(icons[i],ui::red);ImGui::SameLine();ui::label(labels[i],ui::muted);
        ui::label(values[i].c_str(),ui::white,ui::heading);
        ui::end_card();
    }
    ui::begin_card("match",ImVec2(0,204),tr("Информация о матче","Match information","比赛信息"),ui::chart);
    ui::row(tr("Игрок","Player","玩家"),text(player,"name"));
    auto state=text(map,"game_state");
    if(state=="DOTA_GAMERULES_STATE_GAME_IN_PROGRESS")state=tr("Матч идёт","In progress","比赛进行中");
    else if(state=="DOTA_GAMERULES_STATE_PRE_GAME")state=tr("Подготовка","Pre-game","准备阶段");
    else if(state=="DOTA_GAMERULES_STATE_HERO_SELECTION")state=tr("Выбор героя","Hero selection","选择英雄");
    ui::row(tr("Состояние","State","状态"),state);
    ui::row(tr("Добито / денаев","Last hits / denies","正补 / 反补"),text(player,"last_hits")+" / "+text(player,"denies"));
    if(map.empty()||player.empty())ui::wrapped(tr("Часть статистики недоступна в этом режиме игры.","Some statistics are unavailable in this game mode.","部分统计数据在当前游戏模式中不可用。"));
    ui::end_card();
    ui::label(tr("БЫСТРЫЙ ДОСТУП","QUICK ACCESS","快捷访问"),ui::muted);
    float button_width=(width-24)/3;
    for(int i=1;i<=3;i++){
        if(i>1)ImGui::SameLine(0,12);
        auto name=std::string(page_icons[i])+"  "+page_title(i);
        if(ui::button(("quick"+std::to_string(i)).c_str(),name.c_str(),ImVec2(button_width,48)))page_=i;
    }
}
std::string Dashboard::skill_name(const std::string& name,const Json& hero) const {
    if(name=="magnataur_shockwave")return tr("Ударная волна","Shockwave","震荡波");
    if(name=="magnataur_empower")return tr("Усиление","Empower","授予力量");
    if(name=="magnataur_skewer")return tr("Рывок","Skewer","巨角冲撞");
    if(name=="magnataur_reverse_polarity")return tr("Обратная полярность","Reverse Polarity","两极反转");
    auto prefix=short_hero(text(hero,"name",""))+"_";
    return ui::humanize(name.starts_with(prefix)?name.substr(prefix.size()):name);
}
void Dashboard::abilities(const Snapshot& snapshot) {
    auto data=object(snapshot.state,"abilities"),hero=object(snapshot.state,"hero");
    std::vector<std::pair<std::string,Json>> entries;
    for(auto it=data.begin();it!=data.end();++it)if(it.value().is_object()&&it.value().contains("name"))entries.emplace_back(it.key(),it.value());
    std::sort(entries.begin(),entries.end(),[](auto& a,auto& b){return slot_number(a.first)<slot_number(b.first);});
    int visible=0;float width=ImGui::GetContentRegionAvail().x;int columns=width>640?2:1;float card_width=(width-(columns-1)*12)/columns;
    for(auto& [slot,ability]:entries){
        auto name=text(ability,"name","");auto title=skill_name(name,hero);
        if(!ui::matches(title+" "+name,search_))continue;
        if(visible++%columns)ImGui::SameLine(0,12);
        ui::begin_card(slot.c_str(),ImVec2(card_width,158));
        icon("abilities",name,ImVec2(52,52),ui::bolt);ImGui::SameLine(0,13);
        ImGui::BeginGroup();ui::wrapped(title.c_str(),ui::white);
        auto level=std::string(tr("Уровень ","Level ","等级 "))+text(ability,"level");ui::label(level.c_str(),ui::muted);ImGui::EndGroup();
        ImGui::Spacing();
        auto cooldown=number(ability,"cooldown",0);
        ui::row(tr("Перезарядка","Cooldown","冷却时间"),number(ability,"level")<1?tr("Не изучено","Not learned","未学习"):cooldown>0?text(ability,"cooldown")+tr(" сек"," s"," 秒"):tr("Готово","Ready","就绪"));
        ui::end_card();
    }
    if(!visible)empty_state(ui::bolt,tr("Способности не найдены","No abilities found","未找到技能"),tr("Выберите героя или измените поисковый запрос.","Select a hero or change the search query.","请选择英雄或更改搜索内容。"));
}
std::string Dashboard::item_name(const std::string& name) const {
    auto key=name.starts_with("item_")?name.substr(5):name;
    if(key=="tpscroll")return tr("Свиток телепортации","Town Portal Scroll","回城卷轴");
    if(key=="blink")return tr("Кинжал скачка","Blink Dagger","闪烁匕首");
    if(key=="boots")return tr("Сапоги скорости","Boots of Speed","速度之靴");
    if(key=="tango")return tr("Танго","Tango","树之祭祀");
    if(key=="flask")return tr("Лечебная мазь","Healing Salve","治疗药膏");
    if(key=="clarity")return tr("Зелье ясности","Clarity","净化药水");
    if(key=="bottle")return tr("Бутылка","Bottle","魔瓶");
    if(key=="ward_observer")return tr("Наблюдательный вард","Observer Ward","侦查守卫");
    if(key=="ward_sentry")return tr("Сторожевой вард","Sentry Ward","岗哨守卫");
    if(key=="smoke_of_deceit")return tr("Дым обмана","Smoke of Deceit","诡计之雾");
    return text(object(item_names_,key.c_str()),"dname",ui::humanize(name));
}
void Dashboard::inventory(const Snapshot& snapshot) {
    auto data=object(snapshot.state,"items");
    std::vector<std::pair<std::string,Json>> entries;
    for(auto it=data.begin();it!=data.end();++it){
        if(!it.value().is_object()||!it.value().contains("name")||it.key().starts_with("preserved_"))continue;
        auto name=text(it.value(),"name","");
        if((name.empty()||name=="empty")&&!settings_.show_empty)continue;
        if(!ui::matches(item_name(name)+" "+name,search_))continue;
        entries.emplace_back(it.key(),it.value());
    }
    std::sort(entries.begin(),entries.end(),[](auto& a,auto& b){bool an=a.first.starts_with("neutral"),bn=b.first.starts_with("neutral");return an!=bn?!an:slot_number(a.first)<slot_number(b.first);});
    if(ImGui::Checkbox(tr("Показывать пустые слоты","Show empty slots","显示空槽位"),&settings_.show_empty))persist();
    if(entries.empty()){
        ui::begin_card("inventory_empty",ImVec2(0,220));
        empty_state(ui::bag,tr("Инвентарь пуст","Inventory is empty","物品栏为空"),tr("Купленные предметы появятся здесь. Пустые слоты скрыты.","Purchased items will appear here. Empty slots are hidden.","购买的物品将显示在这里。空槽位已隐藏。"));ui::end_card();return;
    }
    float width=ImGui::GetContentRegionAvail().x;int columns=width>640?2:1;float card_width=(width-(columns-1)*12)/columns;
    int i=0;
    for(auto& [slot,item]:entries){
        if(i++%columns)ImGui::SameLine(0,12);
        auto name=text(item,"name","");auto short_name=name.starts_with("item_")?name.substr(5):name;
        ui::begin_card(slot.c_str(),ImVec2(card_width,153));
        icon("items",short_name,ImVec2(64,48),ui::bag);ImGui::SameLine(0,13);
        ImGui::BeginGroup();ui::wrapped(name=="empty"?tr("Пустой слот","Empty slot","空槽位"):item_name(name).c_str(),ui::white);
        std::string place=slot.starts_with("neutral")?tr("Нейтральный предмет","Neutral item","中立物品"):std::string(tr("Слот ","Slot ","槽位 "))+std::to_string(slot_number(slot)+1);
        ui::label(place.c_str(),ui::muted);ImGui::EndGroup();
        ImGui::Spacing();
        ui::row(tr("Заряды","Charges","充能"),text(item,"charges","--"));
        ui::row(tr("Перезарядка","Cooldown","冷却"),number(item,"cooldown")>0?text(item,"cooldown")+tr(" сек"," s"," 秒"):item.contains("cooldown")?tr("Готово","Ready","就绪"):"--");
        ui::end_card();
    }
}
std::string Dashboard::metric_name(const std::string& name) const {
    if(name=="Hero")return tr("Герой","Hero","英雄");
    if(name=="Level")return tr("Уровень","Level","等级");
    if(name=="Health")return tr("Здоровье","Health","生命值");
    if(name=="Gold")return tr("Золото","Gold","金钱");
    if(name=="Last hits / denies")return tr("Добито / денаев","Last hits / denies","正补 / 反补");
    if(name=="Respawn")return tr("Возрождение","Respawn","复活");
    if(name=="Warning")return tr("Внимание","Warning","警告");
    if(name=="Status")return tr("Статус","Status","状态");
    if(name=="Match")return tr("Матч","Match","比赛");
    if(name=="Next minute")return tr("Следующая минута","Next minute","下一分钟");
    if(name=="Next 2-minute mark")return tr("До отметки 2 мин","Next 2-minute mark","下个两分钟点");
    if(name=="Next 3-minute mark")return tr("До отметки 3 мин","Next 3-minute mark","下个三分钟点");
    if(name=="Next 7-minute mark")return tr("До отметки 7 мин","Next 7-minute mark","下个七分钟点");
    return name;
}
void Dashboard::modules() {
    if(ui::button("reload",(std::string(ui::refresh)+"  "+tr("Перезагрузить","Reload modules","重新加载")).c_str(),ImVec2(0,40),true))reload();
    ImGui::SameLine();
    if(ui::button("folder",(std::string(ui::folder)+"  "+tr("Папка модулей","Modules folder","模块文件夹")).c_str(),ImVec2(0,40)))ShellExecuteW(window_,L"open",(root_/"modules").c_str(),nullptr,nullptr,SW_SHOWNORMAL);
    for(auto& module:scripts_.modules){
        std::string title=module->name=="hero_status.lua"?tr("Состояние героя","Hero status","英雄状态"):module->name=="match_clock.lua"?tr("Игровые таймеры","Match timers","比赛计时器"):module->name;
        if(!ui::matches(title+" "+module->name,search_))continue;
        ui::begin_card(module->name.c_str(),ImVec2(0,104+module->rows.size()*30.0f+(!module->error.empty()?70:0)));
        auto x=ImGui::GetCursorPosX();auto y=ImGui::GetCursorPosY();auto available=ImGui::GetContentRegionAvail().x;
        ui::label(module->name=="match_clock.lua"?ui::clock:ui::hero,ui::red);ImGui::SameLine();ui::label(title.c_str(),ui::white,ui::bold);
        ImGui::SetCursorPos(ImVec2(x+available-40,y));
        if(ui::toggle("enabled",module->enabled)){settings_.modules[module->name]=module->enabled;persist();}
        ImGui::SetCursorPosY(y+37);
        ui::label(module->enabled?tr("Включён","Enabled","已启用"):tr("Выключен","Disabled","已禁用"),module->enabled?ui::green:ui::muted);
        if(!module->error.empty())ui::wrapped(module->error.c_str(),ui::red);
        for(auto& [key,value]:module->rows){
            auto label=metric_name(key);std::string display=value;
            if(key=="Hero")display=ui::humanize(value);
            if(value=="Waiting for a fresh Dota snapshot")display=tr("Ожидание данных","Waiting for data","等待数据");
            if(value=="LOW HEALTH")display=tr("МАЛО ЗДОРОВЬЯ","LOW HEALTH","生命值过低");
            ui::row(label.c_str(),display);
        }
        ui::end_card();
    }
}
void Dashboard::connection(const Snapshot& snapshot) {
    ui::begin_card("connection_state",ImVec2(0,172),tr("Состояние подключения","Connection status","连接状态"),ui::plug);
    ui::row(tr("Приёмник","Listener","接收器"),server_.running()?tr("Работает","Running","运行中"):tr("Порт недоступен","Port unavailable","端口不可用"));
    ui::row(tr("Получено пакетов","Snapshots received","已收到数据包"),std::to_string(snapshot.sequence));
    ui::row(tr("Последний пакет","Last snapshot","最近的数据包"),snapshot.age<0?tr("Ещё не получен","Not received yet","尚未收到"):std::to_string(static_cast<int>(snapshot.age))+tr(" сек назад"," s ago"," 秒前"));
    ui::end_card();
    ui::begin_card("dota_setup",ImVec2(0,261),tr("Подключить Dota 2","Connect Dota 2","连接 Dota 2"),ui::download);
    ui::label(tr("Папка игры","Game folder","游戏文件夹"),ui::muted);ImGui::SetNextItemWidth(-1);ImGui::InputText("##dota_path",dota_path_,sizeof dota_path_);
    if(ui::button("install",tr("Установить конфиг","Install configuration","安装配置"),ImVec2(0,40),true)){
        try{auto path=std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(dota_path_)));install_gsi(path,settings_);notify("Конфиг установлен","Configuration installed","配置已安装");}catch(const std::exception& e){failure(e);}
    }
    ImGui::SameLine();
    if(ui::button("launch",(std::string(ui::play)+"  "+tr("Запустить Dota 2","Launch Dota 2","启动 Dota 2")).c_str(),ImVec2(0,40))){
        wchar_t folder[1024]{};DWORD bytes=sizeof folder;
        if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"SteamPath",RRF_RT_REG_SZ,nullptr,folder,&bytes)==ERROR_SUCCESS){
            auto steam=std::filesystem::path(folder)/"steam.exe";auto result=ShellExecuteW(window_,L"open",steam.c_str(),L"-applaunch 570 -gamestateintegration",nullptr,SW_SHOWNORMAL);
            if(reinterpret_cast<INT_PTR>(result)>32)notify("Запуск Dota запрошен","Dota launch requested","已请求启动 Dota");else notify("Не удалось запустить Steam","Steam launch failed","Steam 启动失败");
        }else notify("Steam не найден","Steam was not found","未找到 Steam");
    }
    ui::wrapped(tr("Если игра уже открыта, закройте её перед запуском с GSI. Данные появятся после загрузки матча или демонстрации героя.","Close an already running game before launching with GSI. Data arrives after entering a match or Hero Demo.","使用 GSI 启动前，请关闭已运行的游戏。进入比赛或英雄演示后将收到数据。"));ui::end_card();
    if(ImGui::CollapsingHeader(tr("Дополнительные параметры","Advanced options","高级选项"))){
        ui::begin_card("advanced",ImVec2(0,184));
        ImGui::SetNextItemWidth(150);ImGui::InputInt(tr("Порт GSI","GSI port","GSI 端口"),&proposed_port_);
        if(ui::button("restart",tr("Применить и перезапустить","Apply and restart","应用并重启"),ImVec2(0,38))){
            if(proposed_port_<1024||proposed_port_>65535)notify("Допустимый порт 1024–65535","Port must be 1024–65535","端口范围为 1024–65535");
            else{auto old=settings_.port;server_.stop();if(server_.start(proposed_port_,settings_.token)){settings_.port=proposed_port_;persist();notify("Порт изменён. Установите конфиг заново.","Port changed. Reinstall the configuration.","端口已更改，请重新安装配置。");}else{server_.start(old,settings_.token);notify("Не удалось занять порт","Could not bind port","无法绑定端口");}}
        }
        if(ui::button("export",tr("Экспортировать конфиг","Export configuration","导出配置"),ImVec2(0,38))){std::ofstream file(root_/"gamestate_integration_dotkaxe.cfg");file<<gsi_config(settings_);file.flush();if(file)notify("Конфиг сохранён рядом с приложением","Configuration exported beside the app","配置已导出到应用目录");else notify("Ошибка сохранения","Export failed","导出失败");}
        ui::end_card();
    }
    if(ImGui::CollapsingHeader(tr("Диагностика данных","Data diagnostics","数据诊断"))){auto raw=snapshot.state.dump(2);ui::label(raw.c_str(),ui::muted);}
}
void Dashboard::preferences() {
    ui::begin_card("language_settings",ImVec2(0,156),tr("Язык интерфейса","Interface language","界面语言"),ui::globe);
    const char* names[]{"Русский","English","简体中文"};const char* codes[]{"ru","en","zh"};
    float width=(ImGui::GetContentRegionAvail().x-24)/3;
    for(int i=0;i<3;i++){
        if(i)ImGui::SameLine(0,12);
        if(ui::button(codes[i],names[i],ImVec2(width,42),settings_.language==codes[i])){settings_.language=codes[i];persist();}
    }
    ui::wrapped(tr("Выбор сохраняется автоматически.","Your selection is saved automatically.","选择将自动保存。"));ui::end_card();
    ui::begin_card("display_settings",ImVec2(0,236),tr("Окно и отображение","Window and appearance","窗口与显示"),ui::gear);
    auto option=[&](const char* id,const char* title,bool& value){
        auto p=ImGui::GetCursorPos();auto available=ImGui::GetContentRegionAvail().x;ui::label(title);
        ImGui::SetCursorPos(ImVec2(p.x+available-40,p.y));bool changed=ui::toggle(id,value);ImGui::SetCursorPosY(p.y+38);return changed;
    };
    if(option("topmost",tr("Поверх остальных окон","Always on top","始终置顶"),settings_.topmost)){
        SetWindowPos(window_,settings_.topmost?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);persist();
    }
    if(option("empty",tr("Показывать пустые слоты","Show empty slots","显示空槽位"),settings_.show_empty))persist();
    ui::label(tr("Масштаб текста","Text scale","文字大小"),ui::muted);
    ImGui::SetNextItemWidth(-1);if(ImGui::SliderFloat("##scale",&settings_.scale,.85f,1.25f,"%.2f"))persist();
    ui::end_card();
    auto game_cfg=game_.config();
    ui::begin_card("shortcuts",ImVec2(0,224),tr("Горячие клавиши","Keyboard shortcuts","快捷键"),ui::bolt);
    ui::row(tr("Показать / скрыть меню","Show / hide menu","显示 / 隐藏菜单"),"F8");
    ui::row(tr("Перезагрузить модули","Reload modules","重新加载模块"),"F9");
    ui::row(tr("Автодобивание (переключение)","Auto last hit (toggle)","自动补刀（开关）"),game::hotkey_name(game_cfg.farm_key));
    ui::row(tr("Комбо (удержание)","Combo (hold)","连招（按住）"),game::hotkey_name(game_cfg.combo_key));
    ui::row(tr("Поиск на странице","Search this page","搜索当前页面"),"Ctrl + F");ui::end_card();
}
void Dashboard::draw() {
    auto snapshot=store_.snapshot();
    if(Clock::now()-updated_>=std::chrono::milliseconds(200)){scripts_.update(snapshot);updated_=Clock::now();}
    auto& io=ImGui::GetIO();io.FontGlobalScale=settings_.scale;
    const float rail=58,sidebar=io.DisplaySize.x<1080?210.0f:234.0f,left=rail+sidebar;
    ImGui::SetNextWindowPos(ImVec2(0,0));ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::Begin("DOTKAXE",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar);
    topbar(io.DisplaySize.x,left);navigation(snapshot,rail,sidebar,io.DisplaySize.y);
    ImGui::SetCursorPos(ImVec2(left,54));
    ImGui::PushStyleColor(ImGuiCol_ChildBg,ui::background);ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(22,18));
    ImGui::BeginChild("content",ImVec2(io.DisplaySize.x-left,io.DisplaySize.y-90),ImGuiChildFlags_AlwaysUseWindowPadding);
    switch(page_){case 0:overview(snapshot);break;case 1:abilities(snapshot);break;case 2:inventory(snapshot);break;case 3:modules();break;case 4:connection(snapshot);break;case 6:players();break;case 7:game_map();break;case 8:automation();break;default:preferences();}
    ImGui::Dummy(ImVec2(0,12));ImGui::EndChild();ImGui::PopStyleVar();ImGui::PopStyleColor();
    auto* dl=ImGui::GetWindowDrawList();float y=io.DisplaySize.y-36;
    auto world=game_.snapshot();
    bool connected=world.ready||snapshot.live();
    dl->AddLine(ImVec2(left,y),ImVec2(io.DisplaySize.x,y),ui::border);
    dl->AddCircleFilled(ImVec2(left+22,y+18),3.5f,connected?ui::green:ui::red);
    ImGui::SetCursorPos(ImVec2(left+36,y+9));
    ui::label(world.ready?tr("Клиент Dota 2 подключён","Dota 2 client attached","Dota 2 客户端已连接"):snapshot.live()?tr("GSI подключён","GSI connected","GSI 已连接"):tr("Ожидание Dota 2","Waiting for Dota 2","等待 Dota 2"),ui::muted,ui::caption);
    auto* saved=tr("Сохранено автоматически","Saved automatically","已自动保存");
    ImGui::SetCursorPos(ImVec2(io.DisplaySize.x-22-ImGui::CalcTextSize(saved).x,y+9));ui::label(saved,ui::muted,ui::caption);
    if(!message_[0].empty()&&Clock::now()-message_time_<std::chrono::seconds(5)){
        const auto& msg=message_[settings_.language=="en"?1:settings_.language=="zh"?2:0];
        ImGui::SetCursorPos(ImVec2(left+22,io.DisplaySize.y-92));
        ImGui::PushStyleColor(ImGuiCol_ChildBg,IM_COL32(44,28,34,255));ui::begin_card("toast",ImVec2(io.DisplaySize.x-left-44,44));ui::wrapped(msg.c_str(),ui::white);ui::end_card();ImGui::PopStyleColor();
    }
    ImGui::End();ImGui::PopStyleVar();
}
}
