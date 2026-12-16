#include "dashboard.hpp"
#include "ui.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <shellapi.h>

namespace dx {
namespace {
bool option_row(const char* id,ID3D11ShaderResourceView* tex,const char* glyph,const char* title,const char* detail,bool& value,bool divider=true){
    ImGui::PushID(id);
    auto screen=ImGui::GetCursorScreenPos();
    auto p=ImGui::GetCursorPos();
    float width=ImGui::GetContentRegionAvail().x;
    auto* dl=ImGui::GetWindowDrawList();
    bool has_detail=detail&&*detail;
    float icon_y=screen.y+(has_detail?2.0f:1.0f);
    if(tex){
        dl->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)),ImVec2(screen.x,icon_y),ImVec2(screen.x+24,icon_y+24),ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,5.0f);
        dl->AddRect(ImVec2(screen.x,icon_y),ImVec2(screen.x+24,icon_y+24),ui::border,5.0f);
    }else if(glyph&&*glyph){
        auto gs=ImGui::CalcTextSize(glyph);
        dl->AddText(ImVec2(screen.x+(24.0f-gs.x)*.5f,icon_y+(24.0f-gs.y)*.5f),value?ui::red:ui::muted,glyph);
    }
    ImGui::SetCursorPos(ImVec2(p.x+34,p.y+(has_detail?0.0f:3.0f)));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(p.x+width-56);
    ui::label(title,ui::white);
    if(has_detail){ImGui::PushStyleColor(ImGuiCol_Text,ui::muted);ImGui::TextUnformatted(detail);ImGui::PopStyleColor();}
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    float block_h=std::max(has_detail?38.0f:26.0f,ImGui::GetItemRectSize().y+(has_detail?0.0f:4.0f));
    ImGui::SetCursorPos(ImVec2(p.x+width-38,p.y+(block_h-20.0f)*.5f));
    bool changed=ui::toggle("value",value);
    ImGui::SetCursorPos(ImVec2(p.x,p.y+block_h+(divider?7.0f:2.0f)));
    if(divider){ImGui::Separator();ImGui::Spacing();}
    ImGui::PopID();
    return changed;
}
bool key_picker(const char* id,int& value,int other){
    bool changed=false;ImGui::SetNextItemWidth(104);
    if(ImGui::BeginCombo(id,game::hotkey_name(value).c_str())){
        for(int key=VK_F1;key<=VK_F12;key++){
            bool reserved=key==VK_F8||key==VK_F9||key==other;ImGui::BeginDisabled(reserved);
            if(ImGui::Selectable(game::hotkey_name(key).c_str(),value==key)){value=key;changed=true;}
            ImGui::EndDisabled();
        }ImGui::EndCombo();
    }return changed;
}
bool key_row(const char* id,const char* glyph,const char* title,int& value,int other,bool divider=false){
    ImGui::PushID(id);
    auto screen=ImGui::GetCursorScreenPos();
    auto p=ImGui::GetCursorPos();
    float width=ImGui::GetContentRegionAvail().x;
    auto* dl=ImGui::GetWindowDrawList();
    if(glyph&&*glyph){
        auto gs=ImGui::CalcTextSize(glyph);
        dl->AddText(ImVec2(screen.x+(24.0f-gs.x)*.5f,screen.y+(30.0f-gs.y)*.5f),ui::red,glyph);
    }
    ImGui::SetCursorPos(ImVec2(p.x+34,p.y+6));
    ui::label(title,ui::white);
    ImGui::SetCursorPos(ImVec2(p.x+width-104,p.y));
    bool changed=key_picker("##key",value,other);
    ImGui::SetCursorPos(ImVec2(p.x,p.y+34+(divider?4.0f:0.0f)));
    if(divider){ImGui::Separator();ImGui::Spacing();}
    ImGui::PopID();
    return changed;
}
const game::Unit* local_hero(const game::World& world){for(const auto& unit:world.units)if(unit.index==world.local_index)return &unit;return nullptr;}
std::vector<std::string> steps(const std::string& text){std::vector<std::string> result;std::istringstream input(text);std::string step;while(std::getline(input,step,',')){step.erase(std::remove_if(step.begin(),step.end(),[](unsigned char ch){return std::isspace(ch)!=0;}),step.end());if(!step.empty())result.push_back(step);}return result;}
std::string join(const std::vector<std::string>& list){std::string result;for(const auto& step:list){if(!result.empty())result+=',';result+=step;}return result;}
}
bool Dashboard::apply_game_config(const game::Config& config){
    auto previous=game_.config();
    if(config.farm_key!=previous.farm_key){
        UnregisterHotKey(window_,3);
        if(!RegisterHotKey(window_,3,MOD_NOREPEAT,config.farm_key)){
            farm_hotkey_ok_=RegisterHotKey(window_,3,MOD_NOREPEAT,previous.farm_key)!=FALSE;
            notify("Клавиша занята другим приложением","Hotkey is in use by another application","快捷键已被其他应用占用");return false;
        }
        farm_hotkey_ok_=true;
    }
    game_.configure(config);persist_game();return true;
}
void Dashboard::automation(){
    auto cfg=game_.config();auto world=game_.snapshot();auto status=game_.status();bool changed=false;
    const char* tabs[]{
        tr("Добивание","Last Hit","补刀"),
        tr("Комбо","Combo","连招"),
        tr("Камера","Camera","镜头"),
        tr("Индикация","Visuals","显示"),
        tr("Авто-бой","Combat","自动战斗"),
        tr("Профили","Profiles","配置"),
        tr("Статус","Status","状态")
    };
    ui::pill_tabs("feature_tabs",tabs,7,feature_tab_);
    select_feature_tab_=false;
    ImGui::Spacing();
    const auto* local=local_hero(world);
    std::string hero=local?local->name:combo_hero_;
    if(feature_tab_==1&&!combo_hero_.empty())hero=combo_hero_;
    std::string hero_short=hero.starts_with("npc_dota_hero_")?hero.substr(14):hero;
    ui::begin_card("feature_header",ImVec2(0,76));
    icon("heroes",hero_short,ImVec2(46,46),ui::hero);ImGui::SameLine(0,14);
    ImGui::BeginGroup();
    ui::label(tabs[feature_tab_],ui::white,ui::bold);
    std::string subtitle=hero.empty()
        ?tr("Выбери героя в списке слева или войди в матч","Select a hero from the left list or enter a match","从左侧列表选择英雄或进入比赛")
        :ui::humanize(hero)+(local&&local->name==hero?tr("  •  Активный герой","  •  Live hero","  •  当前英雄"):tr("  •  Профиль героя","  •  Hero profile","  •  英雄配置"));
    ui::label(subtitle.c_str(),ui::muted,ui::caption);
    ImGui::EndGroup();
    bool* enabled=feature_tab_==0?&cfg.farm:feature_tab_==1?&cfg.combo:feature_tab_==2?&cfg.camera_enabled:feature_tab_==3?&cfg.overlay:nullptr;
    if(enabled){
        float width=ImGui::GetWindowWidth();
        const char* state_lbl=*enabled?tr("Включено","Enabled","已启用"):tr("Выключено","Disabled","已关闭");
        auto st_sz=ImGui::CalcTextSize(state_lbl);
        ImGui::SetCursorPos(ImVec2(width-62-st_sz.x-12,17));
        ui::label(state_lbl,*enabled?ui::green:ui::muted);
        ImGui::SetCursorPos(ImVec2(width-56,17));
        changed|=ui::toggle("master",*enabled);
        if(feature_tab_<2){
            auto hk=game::hotkey_name(feature_tab_==0?cfg.farm_key:cfg.combo_key)+"  "+((feature_tab_==0&&!cfg.farm_hold_mode)?tr("переключение","toggle","开关"):tr("удержание","hold","按住"));
            auto hk_sz=ImGui::CalcTextSize(hk.c_str());
            ImGui::SetCursorPos(ImVec2(width-18-hk_sz.x,44));
            ui::label(hk.c_str(),ui::muted,ui::caption);
        }
    }
    ui::end_card();
    ImGui::Spacing();
    switch(feature_tab_){
    case 0:feature_farm(cfg,world,status,changed);break;
    case 1:feature_combo(cfg,world,changed);break;
    case 2:feature_camera(cfg,world,status,changed);break;
    case 3:feature_visuals(cfg,world,changed);break;
    case 4:feature_combat(cfg,world,status,changed);break;
    case 5:feature_profiles();break;
    default:feature_diagnostics(world,status);break;
    }
    if(changed)apply_game_config(cfg);
}
void Dashboard::feature_farm(game::Config& cfg,const game::World& world,const game::Status& status,bool& changed){
    int columns=ImGui::GetContentRegionAvail().x>700?2:1;
    if(!ImGui::BeginTable("farm_layout",columns,ImGuiTableFlags_SizingStretchSame))return;
    ImGui::TableNextColumn();
    ui::begin_card("farm_rules",ImVec2(0,0),tr("Правила добивания","Last-Hit Rules","补刀规则"),ui::bolt);
    changed|=option_row("one_hit",assets_.get("items","quelling_blade"),ui::check,tr("Строго одной тычкой","One hit only","一击补刀"),tr("Атаковать только когда HP уже укладывается в один удар.","Attack only when current HP fits one lethal hit.","仅攻击当前生命值可被一击击杀的目标。"),cfg.last_hit);
    changed|=option_row("deny",assets_.get("items","bfury"),ui::hero,tr("Денай союзных крипов","Deny allied creeps","反补友方小兵"),tr("Добивать союзных крипов ниже 50% HP.","Deny allied creeps below 50% HP.","反补生命值低于 50% 的友方小兵。"),cfg.deny);
    changed|=option_row("neutrals",assets_.get("items","boots"),ui::globe,tr("Нейтральные крипы","Neutral creeps","中立单位"),tr("Включать лесных крипов в выбор целей.","Include jungle neutrals in targeting.","将野怪纳入目标选择。"),cfg.neutrals);
    changed|=option_row("predict",assets_.get("items","tpscroll"),ui::clock,tr("Учёт времени попадания","Impact-time filter","命中时间预测"),tr("Пропускать цель, которая погибнет до прилёта удара.","Skip targets predicted to die before hit impact.","跳过预计会在命中前死亡的目标。"),cfg.prediction);
    changed|=option_row("hold_mode",nullptr,ui::bolt,tr("Режим удержания (Hold)","Hold-to-farm mode","按住启用模式"),tr("Добивает только пока зажата клавиша — не мешает в бою и магазине.","Farms only while hotkey is held — never interrupts shop or fights.","仅按住快捷键时补刀，绝不干扰购物或团战。"),cfg.farm_hold_mode);
    changed|=option_row("shop_guard",assets_.get("items","boots"),ui::shield,tr("Защита магазина и мыши","Shop & manual mouse guard","商店与手动鼠标保护"),tr("Автопауза, когда курсор в магазине/HUD, зажаты кнопки или ты двигаешь мышью.","Auto-pauses when cursor is in Shop/HUD, mouse buttons are held, or cursor moves.","鼠标位于商店/HUD、按键按下或移动鼠标时自动暂停。"),cfg.farm_shop_guard);
    changed|=ui::slider("farm_radius",tr("Радиус поиска","Search radius","搜索范围"),cfg.farm_radius,200,3000,"%.0f",assets_.get("items","blink"),ui::crosshair);
    changed|=ui::slider("mouse_pause",tr("Пауза после движения мыши","Pause after mouse move","移动鼠标后暂停"),cfg.farm_mouse_pause_ms,0,600,"%.0f ms",nullptr,ui::clock);
    ImGui::Separator();ImGui::Spacing();
    changed|=key_row("farm_key",ui::bolt,cfg.farm_hold_mode?tr("Клавиша удержания","Hold hotkey","按住快捷键"):tr("Клавиша переключения","Toggle hotkey","开关键"),cfg.farm_key,cfg.combo_key,false);
    ui::end_card();

    ImGui::TableNextColumn();
    ui::begin_card("farm_calculation",ImVec2(0,0),tr("Расчёт одной тычки","One-Hit Calculation","一击伤害计算"),ui::chart);
    auto* local=local_hero(world);const game::Unit* target=nullptr;float closest=cfg.farm_radius;
    if(local)for(const auto& unit:world.units)if(unit.creep&&unit.alive&&!unit.dormant){float range=game::distance(local->position,unit.position);if(range<closest&&(unit.team!=local->team||cfg.deny)){closest=range;target=&unit;}}
    if(local){
        ui::row(tr("Урон героя","Hero damage","英雄伤害"),std::to_string(static_cast<int>(local->damage_min))+"–"+std::to_string(static_cast<int>(local->damage_max)));
        ui::row(tr("Подготовка удара","Attack point","攻击前摇"),std::to_string(static_cast<int>(local->attack_point*1000))+" ms");
    }
    if(local&&target){
        auto hit=game::forecast_hit(*local,*target,cfg);char number[96];
        std::snprintf(number,sizeof number,"%.0f HP",static_cast<float>(target->health));ui::row(tr("Здоровье цели","Target health","目标生命值"),number);
        std::snprintf(number,sizeof number,"%.0f",hit.damage);ui::row(tr("Урон после брони","Damage after armor","护甲后伤害"),number);
        std::snprintf(number,sizeof number,"<= %.0f HP",std::floor(hit.threshold));ui::row(tr("Порог добивания","Last-hit threshold","补刀阈值"),number);
        std::snprintf(number,sizeof number,"%.0f ms",hit.impact*1000);ui::row(tr("До попадания","Until impact","命中延迟"),number);
        ImGui::Spacing();
        ui::label(hit.lethal?tr("Окно одной тычки активно","One-hit window ready","可一击补刀"):tr("Ожидание порога HP","Waiting for HP threshold","等待生命值阈值"),hit.lethal?ui::green:ui::muted);
    }else{
        ui::wrapped(local?tr("В радиусе нет подходящего крипа для расчёта.","No creep in search radius.","范围内没有可计算的目标。"):tr("Живой расчёт появится после выбора героя в Dota 2.","Live calculation appears after selecting a hero in Dota 2.","在 Dota 2 中选择英雄后显示实时计算。"));
    }
    ui::end_card();
    ImGui::Spacing();
    ui::begin_card("farm_timing",ImVec2(0,0),tr("Точность и задержка","Timing & Margin","时序与余量"),ui::gear);
    changed|=ui::slider("latency",tr("Компенсация ввода и пинга","Input & network latency","输入与网络延迟"),cfg.latency_ms,0,300,"%.0f ms",nullptr,ui::clock);
    changed|=ui::slider("safety",tr("Запас урона","Damage safety margin","伤害余量"),cfg.safety_damage,0,15,"%.0f HP",nullptr,ui::shield);
    ui::end_card();
    ImGui::Spacing();
    ui::begin_card("farm_live",ImVec2(0,0),tr("Текущее состояние","Live State","当前状态"),ui::info);
    auto live_state=farm_state(status.farm_state,cfg.farm_key);
    ui::label(live_state.c_str(),cfg.farm?ui::green:ui::muted);
    ui::end_card();
    ImGui::EndTable();
}
void Dashboard::feature_combo(game::Config& cfg,const game::World& world,bool& changed){
    auto* local=local_hero(world);
    if(combo_hero_.empty())combo_hero_=local?local->name:"npc_dota_hero_magnataur";
    auto sequence=game::combo_sequence(cfg,combo_hero_);
    auto list=steps(sequence);
    bool edited=false;

    int columns=ImGui::GetContentRegionAvail().x>720?2:1;
    if(!ImGui::BeginTable("combo_layout",columns,ImGuiTableFlags_SizingStretchSame))return;
    ImGui::TableNextColumn();
    ui::begin_card("combo_builder",ImVec2(0,0),tr("Способности и предметы (нажми, чтобы добавить)","Abilities & Items (click to append)","技能与物品（点击添加）"),ui::code);
    // Ability icon tiles with REAL ability icons for selected hero
    ui::label(tr("СПОСОБНОСТИ ГЕРОЯ","HERO ABILITIES","英雄技能"),ui::muted,ui::caption);
    const char* ab_keys[]{"Q","W","E","R","D","F"};
    float tile_avail=ImGui::GetContentRegionAvail().x;
    float tile_w=std::clamp((tile_avail-5.0f*8.0f)/6.0f,46.0f,72.0f);
    for(int i=0;i<6;i++){
        if(i>0)ImGui::SameLine(0,8);
        ImGui::PushID(ab_keys[i]);
        auto ab_name=hero_ability_name(world,combo_hero_,ab_keys[i]);
        auto* tex=ab_name.empty()?nullptr:assets_.get("abilities",ab_name);
        auto p=ImGui::GetCursorScreenPos();
        if(ImGui::InvisibleButton("##ab_tile",ImVec2(tile_w,tile_w))&&sequence.size()+3<192){
            list.push_back(ab_keys[i]);edited=true;
        }
        bool hov=ImGui::IsItemHovered();
        auto* dl=ImGui::GetWindowDrawList();
        dl->AddRectFilled(p,ImVec2(p.x+tile_w,p.y+tile_w),IM_COL32(28,32,40,255),8);
        if(tex)dl->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)),ImVec2(p.x+2,p.y+2),ImVec2(p.x+tile_w-2,p.y+tile_w-2),ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,6);
        else{
            auto ks=ImGui::CalcTextSize(ab_keys[i]);
            dl->AddText(ImVec2(p.x+(tile_w-ks.x)*.5f,p.y+(tile_w-ks.y)*.5f),ui::muted,ab_keys[i]);
        }
        dl->AddRect(p,ImVec2(p.x+tile_w,p.y+tile_w),hov?ui::red:ui::border,8,0,hov?1.8f:1.0f);
        // Key badge in top-left corner
        dl->AddRectFilled(ImVec2(p.x+3,p.y+3),ImVec2(p.x+21,p.y+20),IM_COL32(13,15,19,225),4);
        dl->AddText(ui::caption,ui::caption->FontSize,ImVec2(p.x+7,p.y+4),ui::red,ab_keys[i]);
        if(hov){
            ImGui::BeginTooltip();
            ui::label(ab_name.empty()?ab_keys[i]:skill_name(ab_name,Json{{"name",combo_hero_}}).c_str(),ui::white,ui::bold);
            ui::label((std::string(tr("Слот ","Slot ","槽位 "))+ab_keys[i]).c_str(),ui::muted,ui::caption);
            ImGui::EndTooltip();
        }
        ImGui::PopID();
    }
    ImGui::Spacing();
    ui::label(tr("СЛОТЫ ИНВЕНТАРЯ","INVENTORY SLOTS","物品栏槽位"),ui::muted,ui::caption);
    float item_h=std::max(38.0f,tile_w*.76f);
    for(int i=0;i<6;i++){
        if(i>0)ImGui::SameLine(0,8);
        std::string slot_key="item"+std::to_string(i+1);
        ImGui::PushID(slot_key.c_str());
        auto iname=hero_item_name(world,i);
        auto* tex=iname.empty()?nullptr:assets_.get("items",iname);
        auto p=ImGui::GetCursorScreenPos();
        if(ImGui::InvisibleButton("##item_tile",ImVec2(tile_w,item_h))&&sequence.size()+slot_key.size()+1<192){
            list.push_back(slot_key);edited=true;
        }
        bool hov=ImGui::IsItemHovered();
        auto* dl=ImGui::GetWindowDrawList();
        dl->AddRectFilled(p,ImVec2(p.x+tile_w,p.y+item_h),IM_COL32(28,32,40,255),8);
        if(tex)dl->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)),ImVec2(p.x+2,p.y+2),ImVec2(p.x+tile_w-2,p.y+item_h-2),ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,6);
        dl->AddRect(p,ImVec2(p.x+tile_w,p.y+item_h),hov?ui::red:ui::border,8,0,hov?1.8f:1.0f);
        std::string badge=std::to_string(i+1);
        dl->AddRectFilled(ImVec2(p.x+3,p.y+3),ImVec2(p.x+19,p.y+19),IM_COL32(13,15,19,225),4);
        dl->AddText(ui::caption,ui::caption->FontSize,ImVec2(p.x+7,p.y+4),ui::white,badge.c_str());
        if(hov){
            ImGui::BeginTooltip();
            ui::label(iname.empty()?slot_key.c_str():item_name("item_"+iname).c_str(),ui::white,ui::bold);
            ui::label(slot_key.c_str(),ui::muted,ui::caption);
            ImGui::EndTooltip();
        }
        ImGui::PopID();
    }
    ImGui::Spacing();ImGui::Separator();ImGui::Spacing();
    ui::label(tr("ПОСЛЕДОВАТЕЛЬНОСТЬ ШАГОВ","COMBO SEQUENCE","连招步骤"),ui::muted,ui::caption);
    if(list.empty()){
        ui::wrapped(tr("Пусто. Нажми на иконки способностей или предметов выше.","Empty. Click ability or item icons above.","为空，请点击上方技能或物品图标添加。"));
    }
    for(size_t i=0;i<list.size();i++){
        ImGui::PushID(static_cast<int>(i));
        auto p=ImGui::GetCursorPos();
        auto sp=ImGui::GetCursorScreenPos();
        float rw=ImGui::GetContentRegionAvail().x;
        bool no_target=list[i].ends_with('!');
        auto action=no_target?list[i].substr(0,list[i].size()-1):list[i];
        auto* dl=ImGui::GetWindowDrawList();
        dl->AddRectFilled(sp,ImVec2(sp.x+rw,sp.y+38),IM_COL32(28,31,38,255),7);
        dl->AddRect(sp,ImVec2(sp.x+rw,sp.y+38),ui::border,7);
        // Step icon (real ability or item icon!)
        ID3D11ShaderResourceView* stex=nullptr;
        std::string display_title=action;
        if(action.starts_with("item")&&action.size()==5&&action[4]>='1'&&action[4]<='6'){
            auto iname=hero_item_name(world,action[4]-'1');
            stex=assets_.get("items",iname);
            display_title=action+"  •  "+item_name("item_"+iname);
        }else{
            auto ab_name=hero_ability_name(world,combo_hero_,action);
            if(!ab_name.empty()){stex=assets_.get("abilities",ab_name);display_title=action+"  •  "+skill_name(ab_name,Json{{"name",combo_hero_}});}
        }
        dl->AddText(ImVec2(sp.x+10,sp.y+10),ui::muted,(std::to_string(i+1)+".").c_str());
        if(stex)dl->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(stex)),ImVec2(sp.x+30,sp.y+6),ImVec2(sp.x+56,sp.y+32),ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,5);
        else dl->AddRectFilled(ImVec2(sp.x+30,sp.y+6),ImVec2(sp.x+56,sp.y+32),IM_COL32(36,40,48,255),5);
        dl->PushClipRect(sp,ImVec2(sp.x+rw-198,sp.y+38),true);
        dl->AddText(ImVec2(sp.x+64,sp.y+10),ui::white,display_title.c_str());
        dl->PopClipRect();
        // Right controls: No-target toggle + Up/Down/Delete cleanly aligned
        ImGui::SetCursorPos(ImVec2(p.x+rw-192,p.y+10));
        ui::label(tr("Без цели","Instant","无目标"),no_target?ui::red:ui::muted,ui::caption);
        ImGui::SetCursorPos(ImVec2(p.x+rw-132,p.y+9));
        if(ui::toggle("notgt",no_target)){list[i]=action+(no_target?"!":"");edited=true;}
        ImGui::SetCursorPos(ImVec2(p.x+rw-86,p.y+6));
        ImGui::BeginDisabled(i==0);
        if(ui::button("up",ui::arrow_up,ImVec2(24,26))){std::swap(list[i],list[i-1]);edited=true;}
        ImGui::EndDisabled();
        ImGui::SameLine(0,4);
        ImGui::BeginDisabled(i+1==list.size());
        if(ui::button("down",ui::arrow_down,ImVec2(24,26))){std::swap(list[i],list[i+1]);edited=true;}
        ImGui::EndDisabled();
        ImGui::SameLine(0,4);
        bool remove=ui::button("remove",ui::close,ImVec2(24,26));
        ImGui::SetCursorPos(ImVec2(p.x,p.y+44));
        ImGui::PopID();
        if(remove){list.erase(list.begin()+static_cast<ptrdiff_t>(i));edited=true;break;}
    }
    if(edited){sequence=join(list);cfg.combo_profiles[combo_hero_]=sequence;changed=true;}
    ImGui::Spacing();
    if(ImGui::CollapsingHeader(tr("Текстовая строка комбо","Raw sequence string","文本序列"))){
        std::snprintf(combo_sequence_,sizeof combo_sequence_,"%s",sequence.c_str());
        ImGui::SetNextItemWidth(-1);
        if(ImGui::InputText("##sequence",combo_sequence_,sizeof combo_sequence_)){cfg.combo_profiles[combo_hero_]=combo_sequence_;changed=true;}
    }
    ui::end_card();

    ImGui::TableNextColumn();
    ui::begin_card("combo_hero_box",ImVec2(0,0),tr("Выбор профиля героя","Hero Profile","英雄配置"),ui::hero);
    auto cur_label=combo_hero_.empty()?tr("Выбрать героя…","Choose hero…","选择英雄…"):ui::humanize(combo_hero_);
    ImGui::SetNextItemWidth(-1);
    if(ImGui::BeginCombo("##hero_profile",cur_label.c_str())){
        ImGui::InputTextWithHint("##hero_filter",tr("Поиск героя...","Find hero...","搜索英雄..."),hero_filter_,sizeof hero_filter_);
        for(const auto& [key,lbl]:hero_catalog_){
            if(!ui::matches(lbl+" "+key,hero_filter_))continue;
            if(ImGui::Selectable(lbl.c_str(),combo_hero_==key))combo_hero_=key;
        }
        ImGui::EndCombo();
    }
    ImGui::Spacing();
    float bw=(ImGui::GetContentRegionAvail().x-8.0f)*.5f;
    ImGui::BeginDisabled(!local);
    if(ui::button("my_hero",tr("Мой герой","My Hero","我的英雄"),ImVec2(bw,32),true)&&local)combo_hero_=local->name;
    ImGui::EndDisabled();
    ImGui::SameLine(0,8);
    if(ui::button("clear_combo",tr("Очистить","Clear","清空"),ImVec2(bw,32))){cfg.combo_profiles[combo_hero_]="";changed=true;}
    ImGui::Spacing();
    ui::wrapped(tr("Также можно кликать по любому герою в списке слева — у каждого героя свой профиль.","You can also click any hero in the left Hero List — each hero stores its own profile.","也可以直接点击左侧英雄列表，每位英雄独立保存。"));
    ui::end_card();
    ImGui::Spacing();
    ui::begin_card("combo_behavior",ImVec2(0,0),tr("Исполнение","Execution","执行设置"),ui::bolt);
    changed|=key_row("combo_key",ui::bolt,tr("Клавиша удержания","Hold hotkey","按住快捷键"),cfg.combo_key,cfg.farm_key,true);
    changed|=ui::slider("combo_delay",tr("Пауза между шагами","Delay between steps","步骤间隔"),cfg.combo_delay_ms,50,600,"%.0f ms",nullptr,ui::clock);
    changed|=ui::slider("combo_radius",tr("Радиус цели у курсора","Target radius near cursor","光标目标范围"),cfg.combo_target_radius,80,800,"%.0f px",nullptr,ui::crosshair);
    ui::wrapped(tr("Шаги с флагом «Без цели» срабатывают сразу без врага под курсором. Слоты item1–6 проверяют готовность и ману.","Instant steps execute without needing an enemy under cursor. Item slots 1–6 check cooldown and mana.","无目标步骤无需敌人在光标下即可触发，物品槽会自动检查冷却与魔法值。"));
    ui::end_card();
    ImGui::EndTable();
}
void Dashboard::feature_camera(game::Config& cfg,const game::World& world,const game::Status& status,bool& changed){
    int columns=ImGui::GetContentRegionAvail().x>700?2:1;
    if(!ImGui::BeginTable("camera_layout",columns,ImGuiTableFlags_SizingStretchSame))return;
    ImGui::TableNextColumn();
    ui::begin_card("camera_distance",ImVec2(0,0),tr("Отдаление камеры","Camera Distance","镜头距离"),ui::camera);
    changed|=option_row("cam_en",nullptr,ui::camera,tr("Включить управление камерой","Enable camera override","启用镜头控制"),tr("Применяется через dota_camera_distance + кэш клиента, при выключении возвращает исходное значение.","Writes dota_camera_distance + client cache externally and restores originals on disable/exit.","外部修改 dota_camera_distance 与缓存值，关闭或退出时自动恢复。"),cfg.camera_enabled);
    changed|=ui::slider("cam_dist",tr("Дистанция камеры","Camera distance","镜头距离"),cfg.camera_distance,900,3000,"%.0f",nullptr,ui::eye);
    ui::label(tr("БЫСТРЫЕ ПРЕСЕТЫ","QUICK PRESETS","快捷预设"),ui::muted,ui::caption);
    const float presets[]{1200,1450,1650,1900,2200};
    float pw=(ImGui::GetContentRegionAvail().x-4.0f*6.0f)/5.0f;
    for(int i=0;i<5;i++){
        if(i>0)ImGui::SameLine(0,6);
        char lbl[16];std::snprintf(lbl,sizeof lbl,"%.0f",presets[i]);
        bool active=std::abs(cfg.camera_distance-presets[i])<25.0f;
        if(ui::button(("preset"+std::to_string(i)).c_str(),lbl,ImVec2(pw,30),active)){cfg.camera_distance=presets[i];cfg.camera_enabled=true;changed=true;}
    }
    ImGui::Spacing();ImGui::Separator();ImGui::Spacing();
    changed|=ui::slider("cam_pitch",tr("Максимальный наклон (Pitch)","Max camera pitch","最大俯仰角"),cfg.camera_pitch,40,85,"%.0f°",nullptr,ui::sliders);
    ui::end_card();

    ImGui::TableNextColumn();
    ui::begin_card("camera_visuals",ImVec2(0,0),tr("Туман и дальность прорисовки","Fog & Far Clipping Plane","迷雾与远景裁剪"),ui::globe);
    changed|=option_row("cam_fog",assets_.get("items","smoke_of_deceit"),ui::eye,tr("Отключить туман (fog_enable)","Disable map fog (fog_enable)","禁用地图迷雾"),tr("Убирает дымку и затемнение при отдалённой камере.","Removes atmospheric fog when zoomed out.","拉远镜头时移除大气迷雾。"),cfg.camera_disable_fog);
    changed|=option_row("cam_farz",assets_.get("items","ward_observer"),ui::globe,tr("Авто-дальность прорисовки (r_farz)","Auto far clipping (r_farz)","自动远景裁剪"),tr("Увеличивает r_farz, чтобы края карты не обрезались в черноту.","Expands r_farz so distant terrain does not clip to black.","自动提高 r_farz 防止远景地形黑屏裁剪。"),cfg.camera_override_farz,false);
    ui::end_card();
    ImGui::Spacing();
    ui::begin_card("camera_status",ImVec2(0,0),tr("Состояние ConVar клиента","Client ConVar Status","客户端 ConVar 状态"),ui::plug);
    ui::row(tr("ConVar-резолвер","ConVar resolver","ConVar 解析"),world.camera_ready?tr("Найден","Resolved","已解析"):"—");
    ui::row(tr("Доступ к записи","Write access","写入权限"),world.camera_writable?tr("Чтение + запись","Read / Write","读写可用"):world.ready?tr("Только чтение","Read-only","仅只读"):"—");
    char live_dist[32];std::snprintf(live_dist,sizeof live_dist,"%.0f",world.camera_distance_live);
    ui::row(tr("Текущая дистанция","Live client distance","客户端当前距离"),world.ready?live_dist:"—");
    ui::row(tr("Применение","Override active","当前生效"),status.camera_active?tr("Активно","Active","已生效"):tr("Не активно","Inactive","未生效"));
    ui::end_card();
    ImGui::EndTable();
}
void Dashboard::feature_visuals(game::Config& cfg,const game::World& world,bool& changed){
    const char* sections[]{
        tr("Герои","Heroes","英雄"),
        tr("Радиусы 3D","3D Ranges","3D 范围圈"),
        tr("Карта и HUD","Map & HUD","地图与 HUD")
    };
    ui::pill_tabs("visual_subtabs",sections,3,visual_tab_);
    ImGui::Spacing();
    int columns=ImGui::GetContentRegionAvail().x>700?2:1;
    if(!ImGui::BeginTable("visual_layout",columns,ImGuiTableFlags_SizingStretchSame))return;
    ImGui::TableNextColumn();
    ui::begin_card("visual_fields",ImVec2(0,0),sections[visual_tab_],ui::eye);
    if(visual_tab_==0){
        changed|=option_row("hero_info",assets_.get("hero_icons","invoker"),ui::hero,tr("Панель над хелсбаром героев","Hero HUD above healthbar","英雄血条上方信息"),"",cfg.heroes);
        changed|=option_row("abilities",assets_.get("items","refresher"),ui::bolt,tr("Способности, КД и нехватка маны","Abilities, cooldowns & OOM","技能、冷却与蓝量不足"),"",cfg.ability_icons);
        changed|=option_row("items",assets_.get("items","blink"),ui::bag,tr("Предметы, КД и заряды","Items, cooldowns & charges","物品、冷却与充能"),"",cfg.items);
        changed|=option_row("cd_only",nullptr,ui::clock,tr("Показывать только скиллы/предметы в КД","Show only abilities/items on CD","仅显示冷却中的技能/物品"),"",cfg.cooldowns_only);
        changed|=option_row("mp",nullptr,ui::chart,tr("Точные HP / мана над баром","Exact HP / mana strip","精确血量与魔法条"),"",cfg.mana_bars);
        changed|=option_row("statuses",assets_.get("items","black_king_bar"),ui::shield,tr("Статусы (STUN / HEX / BKB / INVIS)","Status badges (STUN/HEX/BKB/INVIS)","状态标签"),"",cfg.hero_status_badges);
        changed|=option_row("names",nullptr,ui::hero,tr("Доп. имя героя","Extra hero name badge","额外英雄名称"),"",cfg.names);
        changed|=option_row("hp",nullptr,ui::chart,tr("Доп. полоса здоровья","Extra custom health bar","额外自定义血条"),"",cfg.health_bars);
        changed|=option_row("allies",nullptr,ui::hero,tr("Показывать союзников","Show allies","显示友军"),"",cfg.show_allies);
        changed|=option_row("enemies",nullptr,ui::hero,tr("Показывать противников","Show enemies","显示敌军"),"",cfg.show_enemies,false);
    }else if(visual_tab_==1){
        changed|=option_row("vbe",assets_.get("items","ward_sentry"),ui::eye,tr("Видимость врагом (VBE / TrueSight)","Visible by enemy & TrueSight","敌方视野与真视提示"),tr("Подсветка кольца вокруг героя при TrueSight или в радиусе обзора врагов.","Shows ring around your hero under TrueSight or enemy vision.","受真视或在敌方视野内时显示提示圈。"),cfg.visible_by_enemy);
        changed|=option_row("rng_atk",assets_.get("items","quelling_blade"),ui::crosshair,tr("Радиус атаки героя","Hero attack range","攻击范围圈"),tr("3D-кольцо текущей дальности атаки вокруг твоего героя.","3D ground ring of your hero's attack range.","英雄周围显示攻击距离圈。"),cfg.range_attack);
        changed|=option_row("rng_blink",assets_.get("items","blink"),ui::bolt,tr("Радиус Blink Dagger (1200)","Blink Dagger range (1200)","跳刀范围 (1200)"),tr("Автоматически отображается при наличии Blink в инвентаре.","Shown automatically when Blink Dagger is equipped.","装备闪烁匕首时自动显示。"),cfg.range_blink);
        changed|=option_row("rng_xp",assets_.get("items","ultimate_scepter"),ui::chart,tr("Радиус получения опыта (1500)","Experience range (1500)","经验范围 (1500)"),"",cfg.range_xp);
        changed|=option_row("rng_tower",assets_.get("items","aegis"),ui::shield,tr("Радиус атаки вышек (850)","Tower attack range (850)","防御塔攻击范围 (850)"),tr("Красные кольца вокруг вражеских башен на земле.","Red 3D rings around enemy towers.","敌方防御塔周围显示红色攻击圈。"),cfg.range_towers);
        changed|=option_row("rng_ward",assets_.get("items","ward_observer"),ui::globe,tr("Радиусы вардов (Obs 1600 / Sen 1050)","Ward ranges (Obs 1600 / Sen 1050)","守卫范围圈"),"",cfg.range_wards,false);
    }else{
        changed|=option_row("minimap",nullptr,ui::globe,tr("Миникарта на оверлее","Overlay minimap","叠加层小地图"),tr("Портреты героев, варды, руны, ТП и события в тумане.","Hero portraits, wards, runes, TPs and fog events.","显示英雄头像、眼位、神符、传送与迷雾事件。"),cfg.minimap);
        changed|=option_row("maphack_p",assets_.get("items","smoke_of_deceit"),ui::eye,tr("Map Hack в тумане (частицы / ТП / лес / Рошан)","Fog Map Hack (particles / TPs / jungle / Roshan)","迷雾粒子透视（传送/野区/肉山/开雾）"),tr("Читает CDOTA_ParticleManager: телепорты, Smoke, Blink, удары Рошана и касты в темноте.","Reads CDOTA_ParticleManager: teleports, Smoke, Blink, Roshan slams and fog casts.","读取客户端粒子管理器：传送、开雾、跳刀、肉山与迷雾技能。"),cfg.maphack_particles);
        changed|=option_row("proj",assets_.get("items","rod_of_atos"),ui::crosshair,tr("Траектории снарядов и скиллшотов","Spell & skillshot projectile trajectories","弹道与非指向技能轨迹"),tr("Показывает линии полёта направленных и линейных скиллов (Hook, Arrow, Assassinate и др.).","Draws live flight beams for tracking and linear spell projectiles.","显示指向性与线性技能弹道轨迹。"),cfg.projectiles);
        changed|=option_row("alerts",assets_.get("items","sphere"),ui::warning,tr("Лента уведомлений справа (касты / ТП / туман)","Right-side alert feed (casts / TPs / fog)","右侧提示卡片（施法/传送/迷雾）"),tr("Карточки-уведомления в стиле Umbrella с иконками и таймерами.","Umbrella-style alert toast cards with hero/spell icons and countdown bars.","Umbrella 风格提示卡片，附带图标与倒计时进度条。"),cfg.alert_feed);
        changed|=option_row("tp",assets_.get("items","tpscroll"),ui::bolt,tr("Точки телепортации","Teleport destinations","传送目标点"),"",cfg.teleports);
        changed|=option_row("wards",assets_.get("items","ward_observer"),ui::eye,tr("Варды (Observer / Sentry)","Wards (Observer / Sentry)","侦查与岗哨守卫"),tr("Помечает союзный вард, если он под вражеским Sentry (TrueSight).","Flags allied wards exposed by enemy TrueSight.","若友方眼位处于敌方真视下会发出警告。"),cfg.wards);
        changed|=option_row("runes",assets_.get("items","gem"),ui::coins,tr("Активные руны","Active runes","地图神符"),"",cfg.rune_markers);
        changed|=option_row("rosh",assets_.get("items","aegis"),ui::clock,tr("Панель Рошана и Глифа","Roshan & Glyph HUD","肉山与防御符文面板"),"",cfg.roshan_hud);
        changed|=option_row("markers",assets_.get("items","quelling_blade"),ui::check,tr("Метки одной тычки на крипах","One-hit creep markers","小兵一击补刀标记"),"",cfg.markers);
        changed|=option_row("hud",nullptr,ui::info,tr("Панель статуса добивания","Last-hit status HUD","补刀状态面板"),"",cfg.show_hud);
        changed|=ui::slider("map_size",tr("Размер миникарты","Minimap size","小地图大小"),cfg.map_size,180,360,"%.0f px",nullptr,ui::globe);
    }
    ui::end_card();

    ImGui::TableNextColumn();
    ui::begin_card("visual_preview",ImVec2(0,256),tr("Живой предпросмотр","Live Preview","实时预览"),ui::chart);
    if(visual_tab_==0){
        const game::Unit* preview=nullptr;
        for(const auto& unit:world.units)if(game::overlay_hero(unit)){preview=&unit;if(unit.team!=world.local_team)break;}
        if(preview){
            auto p=ImGui::GetCursorScreenPos();
            float cx=p.x+ImGui::GetContentRegionAvail().x*.5f,cy=p.y+138.0f;
            auto* pdl=ImGui::GetWindowDrawList();
            // Reference native Dota healthbar aligned identically to in-game y offsets
            pdl->AddRectFilled(ImVec2(cx-54,cy-33),ImVec2(cx+54,cy-21),preview->team==world.local_team?ui::green:ui::red,2);
            pdl->AddRectFilled(ImVec2(cx-54,cy-20),ImVec2(cx+54,cy-15),ui::blue,1);
            draw_hero_annotation(world,*preview,pdl,cx,cy,cfg);
            ui::label(ui::humanize(preview->name).c_str(),ui::muted,ui::caption);
            ImGui::Dummy(ImVec2(0,152));
        }else{
            ui::wrapped(tr("Предпросмотр использует реальные данные героя из Dota 2 и появится после загрузки карты.","Preview uses real hero data from Dota 2 and appears once a map loads.","实时预览使用 Dota 2 真实英雄数据，载入地图后自动显示。"));
        }
    }else if(visual_tab_==1){
        auto legend_row=[&](ImU32 col,const char* txt){
            auto sp=ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(sp.x+7,sp.y+9),5.0f,col,16);
            ImGui::SetCursorPosX(ImGui::GetCursorPosX()+22);
            ui::label(txt,ui::white);
        };
        legend_row(ui::red,tr("Вышки врага (850) / VBE тревога","Enemy towers (850) / VBE alert","敌方防御塔 (850) / 视野警报"));
        legend_row(ui::green,tr("Дальность атаки твоего героя","Your hero attack range","自身攻击范围"));
        legend_row(ui::blue,tr("Blink Dagger (1200) / Sentry (1050)","Blink Dagger (1200) / Sentry (1050)","跳刀 (1200) / 真眼 (1050)"));
        legend_row(ui::amber,tr("Observer Ward (1600) / Опыт (1500)","Observer Ward (1600) / XP (1500)","假眼 (1600) / 经验 (1500)"));
    }else{
        auto p=ImGui::GetCursorScreenPos();float size=std::min(192.0f,ImGui::GetContentRegionAvail().x);
        draw_world_map(world,ImGui::GetWindowDrawList(),p,size);ImGui::Dummy(ImVec2(size,size));
    }
    ui::end_card();
    ImGui::Spacing();
    ui::begin_card("visual_appearance",ImVec2(0,0),tr("Внешний вид оверлея","Overlay Appearance","叠加层外观"),ui::sliders);
    changed|=ui::slider("overlay_scale",tr("Масштаб индикаторов","Annotation scale","指示器缩放"),cfg.overlay_scale,.7f,1.6f,"%.2f",nullptr,ui::sliders);
    float opacity_pct=cfg.overlay_opacity*100.0f;
    if(ui::slider("opacity",tr("Непрозрачность подложки","Panel opacity","面板不透明度"),opacity_pct,30,100,"%.0f%%",nullptr,ui::eye)){
        cfg.overlay_opacity=std::clamp(opacity_pct*.01f,.3f,1.0f);changed=true;
    }
    ui::end_card();
    ImGui::EndTable();
}
void Dashboard::feature_combat(game::Config& cfg,const game::World&,const game::Status& status,bool& changed){
    int columns=ImGui::GetContentRegionAvail().x>700?2:1;
    if(!ImGui::BeginTable("combat_layout",columns,ImGuiTableFlags_SizingStretchSame))return;
    ImGui::TableNextColumn();
    ui::begin_card("kill_stealer",ImVec2(0,0),tr("Добивание героев (Kill Stealer)","Kill Stealer","自动抢人头"),ui::crosshair);
    changed|=option_row("ks_ind",assets_.get("items","dagon_5"),ui::crosshair,tr("Индикатор летального урона","Lethal damage indicator","击杀提示"),tr("Показывает зелёную метку KILL или остаток HP над врагами для Dagon / Shiva's с учётом маг. резиста.","Shows green KILL badge or remaining HP deficit for Dagon / Shiva's after magic resistance.","考虑魔抗后显示 Dagon / 希瓦的击杀标记或差值。"),cfg.kill_indicator);
    changed|=option_row("ks_auto",assets_.get("items","shivas_guard"),ui::bolt,tr("Авто-добивание предметами","Auto kill-steal items","自动物品击杀"),tr("Автоматически применяет Dagon 1–5 или Shiva's Guard, если враг в радиусе, без БКБ/неуязвимости и умирает от удара.","Automatically casts Dagon 1–5 or Shiva's Guard when enemy is in range, vulnerable and lethal.","敌人在射程内、无魔免且可击杀时自动施放达贡或希瓦。"),cfg.kill_steal,false);
    ui::end_card();

    ImGui::TableNextColumn();
    ui::begin_card("auto_save_card",ImVec2(0,0),tr("Умный Авто-сейв и Доджер (по типам угроз)","Smart Auto-Save & Dodger (threat-aware)","智能保命与躲技能"),ui::shield);
    changed|=option_row("cast_alert",assets_.get("items","sphere"),ui::warning,tr("Предупреждение о кастах врагов","Enemy cast & AoE thinker alert","敌方施法与范围警报"),tr("Подсвечивает кастующих врагов и опасные AoE-зоны (Sun Strike, Torrent, LSA, Split Earth).","Highlights casting enemies and AoE ground thinkers (Sun Strike, Torrent, LSA, Split Earth).","高亮施法中的敌人及地面危险区域。"),cfg.enemy_cast_alert);
    changed|=option_row("auto_save",assets_.get("items","aegis"),ui::shield,tr("Включить умный Авто-сейв","Enable smart Auto-Save","启用智能保命"),tr("Каждый предмет срабатывает строго от своей угрозы (Лотус не жмётся от тычек с руки!).","Each defensive item triggers strictly for its matching threat (Lotus never fires on right-clicks!).","每件保命装仅针对对应威胁触发（莲花绝不对普攻触发）。"),cfg.auto_save);
    changed|=option_row("save_heal",assets_.get("items","faerie_fire"),ui::check,tr("Хил при низком HP","Emergency heal at low HP","低血量急救回复"),tr("Faerie Fire, Wand/Stick (>=3 заряда), Cheese, Greaves, Mekansm, Satanic (в радиусе атаки).","Faerie Fire, Wand/Stick (>=3 charges), Cheese, Greaves, Mekansm, Satanic (in attack range).","仙灵之火、魔棒(>=3充能)、奶酪、大鞋、梅肯、撒旦。"),cfg.auto_save_heal);
    changed|=option_row("save_phys",assets_.get("items","satanic"),ui::shield,tr("Защита от тычек с руки","Anti-physical right-click save","防普攻保命"),tr("Ghost Scepter (когда нет маг. каста), Crimson Guard, Blade Mail при физ. фокусе.","Ghost Scepter (when no magic cast), Crimson Guard, Blade Mail under physical focus.","遭受普攻集火时使用绿杖、赤红甲或刃甲。"),cfg.auto_save_phys);
    changed|=option_row("save_dispel",assets_.get("items","manta"),ui::refresh,tr("Диспел дебаффов (Silence/Root/Orchid)","Dispel debuffs (Silence/Root/Orchid)","驱散负面状态"),tr("Manta, Disperser, Greaves или Lotus (диспел) только при активном дебаффе.","Manta, Disperser, Greaves or Lotus (dispel) only while afflicted by a dispellable debuff.","仅在中了可驱散负面状态时使用分身/散魂/大鞋/莲花。"),cfg.auto_save_dispel);
    changed|=option_row("save_reflect",assets_.get("items","lotus_orb"),ui::bolt,tr("Отражение направленных скиллов (Lotus)","Reflect unit-target spells (Lotus Orb)","莲花反射指向性技能"),tr("Только Lotus Orb и только когда враг в радиусе кастует направленный скилл, глядя на тебя.","Lotus Orb only when an enemy in range casts a unit-target spell while facing you.","仅当敌人面对你施放指向性技能时开启莲花。"),cfg.auto_save_reflect);
    changed|=option_row("save_bkb",assets_.get("items","black_king_bar"),ui::shield,tr("БКБ / додж опасных ультов","BKB / dodge dangerous spells","BKB / 躲避危险大招"),tr("BKB, Manta, Eul's или Glimmer против опасных направленных и AoE-кастов (выкл. по умолчанию).","BKB, Manta, Eul's or Glimmer against dangerous unit-target and AoE casts (off by default).","针对危险技能开启 BKB/分身/风杖/微光（默认关闭）。"),cfg.auto_save_bkb);
    changed|=ui::slider("save_hp",tr("Порог HP для хила и физ-сейва","Low-HP threshold for heal / phys save","急救血量阈值"),cfg.auto_save_hp_pct,5,60,"%.0f%%",assets_.get("items","magic_wand"),ui::shield);
    if(!status.last_action.empty()){
        ImGui::Separator();ImGui::Spacing();
        ui::row(tr("Последнее действие","Last action","最近操作"),status.last_action);
    }
    ui::end_card();
    ImGui::EndTable();
}
void Dashboard::feature_profiles(){
    ui::begin_card("profiles",ImVec2(0,0),tr("Локальные профили настроек","Local Configuration Profiles","本地配置方案"),ui::folder);
    ui::wrapped(tr("Сохраняются все игровые настройки: добивание, камера, 3D-радиусы, авто-бой и профили комбо всех героев. Язык и GSI-токен в профиль не входят.","Saves all gameplay settings: last-hit, camera, 3D ranges, combat helpers and all hero combos. Language and GSI token are excluded.","保存所有游戏设置与英雄连招，不包含语言和 GSI 令牌。"));
    ImGui::Spacing();
    float sw=std::min(150.0f,(ImGui::GetContentRegionAvail().x-16.0f)/3.0f);
    for(int i=0;i<3;i++){
        if(i>0)ImGui::SameLine(0,8);
        auto title=std::string(tr("Профиль ","Profile ","配置 "))+std::to_string(i+1);
        if(ui::button(("slot"+std::to_string(i)).c_str(),title.c_str(),ImVec2(sw,34),profile_slot_==i))profile_slot_=i;
    }
    auto directory=root_/"profiles",file=directory/("profile_"+std::to_string(profile_slot_+1)+".json");
    ImGui::Spacing();ImGui::Separator();ImGui::Spacing();
    if(ui::button("save_profile",tr("Сохранить текущий","Save current","保存当前配置"),ImVec2(176,34),true))try{
        std::filesystem::create_directories(directory);
        auto temporary=file;temporary+=L".tmp";
        {std::ofstream output(temporary,std::ios::binary|std::ios::trunc);output<<Json{{"version",1},{"game",game::config_json(game_.config())}}.dump(2);output.flush();if(!output)throw std::runtime_error("Cannot write profile");}
        if(!MoveFileExW(temporary.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot replace profile");
        notify("Профиль сохранён","Profile saved","配置已保存");
    }catch(const std::exception& error){failure(error);}
    ImGui::SameLine(0,8);
    ImGui::BeginDisabled(!std::filesystem::exists(file));
    if(ui::button("load_profile",tr("Применить","Apply","应用"),ImVec2(124,34)))try{
        std::ifstream input(file);auto profile=Json::parse(input);
        if(!profile.contains("game")||!profile["game"].is_object())throw std::runtime_error("Invalid profile");
        if(apply_game_config(game::read_config(profile["game"])))notify("Профиль применён","Profile applied","配置已应用");
    }catch(const std::exception& error){failure(error);}
    ImGui::EndDisabled();
    ImGui::SameLine(0,8);
    if(ui::button("open_profiles",ui::folder,ImVec2(40,34))){std::filesystem::create_directories(directory);ShellExecuteW(window_,L"open",directory.c_str(),nullptr,nullptr,SW_SHOWNORMAL);}
    ui::end_card();
}
void Dashboard::feature_diagnostics(const game::World& world,const game::Status& status){
    ui::begin_card("diagnostics",ImVec2(0,0),tr("Подключение и выполнение","Connection & Runtime Diagnostics","连接与运行诊断"),ui::plug);
    ui::row(tr("Клиент Dota 2","Dota 2 client","Dota 2 客户端"),world.ready?tr("Подключён","Connected","已连接"):tr("Ожидание","Waiting","等待"));
    ui::row(tr("Сущности / schema-классы","Entities / schema classes","实体 / 类"),std::to_string(world.identities)+" / "+std::to_string(world.classes));
    ui::row(tr("Матрица проекции","Projection matrix","投影矩阵"),world.matrix_valid?tr("Получена","Available","可用"):"—");
    ui::row(tr("Камера (ConVar / запись)","Camera (ConVar / write)","镜头 (ConVar / 写入)"),std::string(world.camera_ready?"OK":"—")+" / "+(world.camera_writable?tr("Запись","RW","读写"):"RO"));
    ui::row(tr("ParticleManager (MapHack)","ParticleManager (MapHack)","粒子管理器 (迷雾)"),world.particle_manager_ready?("OK ("+std::to_string(world.live_particles)+")"):"—");
    ui::row(tr("ProjectileManager","ProjectileManager","弹道管理器"),world.projectile_manager_ready?("OK ("+std::to_string(world.projectiles.size())+")"):"—");
    ui::row(tr("Привязки клавиш","Key bindings","按键绑定"),status.key_bindings_loaded?tr("Импортированы","Imported","已导入"):"—");
    ui::row(tr("Видимость врагом (VBE)","Visible by enemy","敌方视野状态"),status.visible_via_truesight?"TRUE SIGHT":status.visible_to_enemy?tr("Виден","Visible","可见"):"—");
    ui::row(tr("Крипов рядом / на экране","Creeps nearby / on screen","附近 / 屏幕小兵"),std::to_string(status.nearby_creeps)+" / "+std::to_string(status.onscreen_creeps));
    ui::row(tr("Приказы клиент / сервер","Orders client / server","指令 客户端 / 服务器"),std::to_string(world.outgoing_orders)+" / "+std::to_string(world.server_orders));
    ui::row(tr("Отправлено действий","Actions sent","已发送操作"),std::to_string(status.commands));
    ImGui::Spacing();ImGui::Separator();ImGui::Spacing();
    auto diag_state=farm_state(status.farm_state,game_.config().farm_key);
    ui::wrapped(diag_state.c_str(),ui::white);
    if(!world.error.empty())ui::wrapped(world.error.c_str(),ui::red);
    if(!status.last_action.empty())ui::wrapped(status.last_action.c_str(),ui::muted);
    ui::end_card();
}
}