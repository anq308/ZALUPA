#include "dashboard.hpp"
#include "ui.hpp"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <vector>

namespace dx {
namespace {
constexpr float kPi=3.1415926535f;
void draw_shadow_text(ImDrawList* draw,ImFont* font,float size,ImVec2 pos,ImU32 color,const char* text){
    draw->AddText(font,size,ImVec2(pos.x+1,pos.y+1),IM_COL32(0,0,0,220),text);
    draw->AddText(font,size,pos,color,text);
}
void draw_world_circle(const game::World& world,const game::Vec3& center,float radius,float width,float height,ImDrawList* draw,ImU32 color,float thickness=1.25f,int segments=72){
    if(radius<=10||!world.matrix_valid)return;
    ImVec2 prev{};bool has_prev=false;
    for(int i=0;i<=segments;i++){
        float angle=2.0f*kPi*static_cast<float>(i)/static_cast<float>(segments);
        game::Vec3 pt{center.x+std::cos(angle)*radius,center.y+std::sin(angle)*radius,center.z+10.0f};
        float sx=0,sy=0;
        bool ok=game::project_unclipped(world,pt,width,height,sx,sy);
        if(ok&&has_prev&&std::hypot(sx-prev.x,sy-prev.y)<width*.75f){
            draw->AddLine(prev,ImVec2(sx,sy),color,thickness);
        }
        prev=ImVec2(sx,sy);has_prev=ok;
    }
}
void draw_world_circle_filled(const game::World& world,const game::Vec3& center,float radius,float width,float height,ImDrawList* draw,ImU32 fill_col,ImU32 ring_col,float thickness=1.5f,int segments=56){
    if(radius<=10||!world.matrix_valid)return;
    std::vector<ImVec2> pts;
    pts.reserve(segments);
    bool all_valid=true;
    for(int i=0;i<segments;i++){
        float angle=2.0f*kPi*static_cast<float>(i)/static_cast<float>(segments);
        game::Vec3 pt{center.x+std::cos(angle)*radius,center.y+std::sin(angle)*radius,center.z+12.0f};
        float sx=0,sy=0;
        if(game::project_unclipped(world,pt,width,height,sx,sy))pts.emplace_back(sx,sy);
        else all_valid=false;
    }
    if(all_valid&&pts.size()>=16&&((fill_col>>24)&0xFF)>0){
        draw->AddConvexPolyFilled(pts.data(),static_cast<int>(pts.size()),fill_col);
    }
    // Soft subtle glow pass + crisp sharp inner line (clean Umbrella ring aesthetic)
    ImU32 glow=IM_COL32((ring_col>>0)&255,(ring_col>>8)&255,(ring_col>>16)&255,((ring_col>>24)&255)/5);
    draw_world_circle(world,center,radius,width,height,draw,glow,thickness*2.4f,segments);
    draw_world_circle(world,center,radius,width,height,draw,ring_col,thickness,segments);
}
void draw_glow_line(ImDrawList* draw,ImVec2 a,ImVec2 b,ImU32 glow,ImU32 core,float width=2.2f){
    draw->AddLine(a,b,glow,width*3.0f);
    draw->AddLine(a,b,core,width);
}
void draw_radial_ring(ImDrawList* draw,ImVec2 center,float radius,float frac,ImU32 bg,ImU32 col,float thickness=2.5f){
    draw->AddCircle(center,radius,bg,32,thickness);
    if(frac>.01f){
        float a0=-kPi*.5f;
        float a1=a0+2.0f*kPi*std::clamp(frac,0.0f,1.0f);
        draw->PathClear();
        draw->PathArcTo(center,radius,a0,a1,28);
        draw->PathStroke(col,0,thickness);
    }
}
const char* rune_label(int type){
    switch(type){
    case 0:return "DD";
    case 1:return "HASTE";
    case 2:return "ILLU";
    case 3:return "INVIS";
    case 4:return "REGEN";
    case 5:return "BOUNTY";
    case 6:return "ARCANE";
    case 7:return "WATER";
    case 8:return "WISDOM";
    case 9:return "SHIELD";
    default:return "RUNE";
    }
}
ImU32 rune_color(int type){
    switch(type){
    case 0:return IM_COL32(78,158,245,255);
    case 1:return IM_COL32(235,68,74,255);
    case 2:return IM_COL32(245,208,76,255);
    case 3:return IM_COL32(184,116,245,255);
    case 4:return IM_COL32(76,204,136,255);
    case 5:return IM_COL32(245,180,66,255);
    case 6:return IM_COL32(232,102,218,255);
    case 7:return IM_COL32(82,210,235,255);
    case 8:return IM_COL32(142,126,255,255);
    case 9:return IM_COL32(198,212,235,255);
    default:return ui::amber;
    }
}
bool has_blink(const game::Unit& hero){
    for(const auto& item:hero.items){
        if(item.slot>=0&&item.slot<=5&&(item.name=="item_blink"||item.name=="item_overwhelming_blink"||item.name=="item_swift_blink"||item.name=="item_arcane_blink"))return true;
    }
    return false;
}
}
void Dashboard::toggle_farm(){
    auto cfg=game_.config();
    if(cfg.farm_hold_mode)return;
    cfg.farm=!cfg.farm;game_.configure(cfg);persist_game();
    auto key=game::hotkey_name(cfg.farm_key);
    if(cfg.farm){
        auto ru="Автодобивание включено / "+key+" — выключить";
        auto en="Auto last hit enabled / "+key+" to disable";
        auto zh="自动补刀已启用 / "+key+" 关闭";
        notify(ru.c_str(),en.c_str(),zh.c_str());
    }else notify("Автодобивание выключено","Auto last hit disabled","自动补刀已关闭");
}
std::string Dashboard::farm_state(game::FarmState state,int farm_key)const{
    using game::FarmState;
    switch(state){
    case FarmState::Off:{
        auto key=game::hotkey_name(farm_key);
        if(settings_.language=="en")return "Off / "+key+" to enable";
        if(settings_.language=="zh")return "已关闭 / "+key+" 启用";
        return "Выключено / "+key+" — включить";
    }
    case FarmState::WaitingClient:return tr("Ожидание клиента Dota","Waiting for Dota client","等待 Dota 客户端");
    case FarmState::MissingProjection:return tr("Нет проекции на экран","No screen projection","缺少屏幕投影");
    case FarmState::MissingBindings:return tr("Не удалось импортировать клавиши","Key bindings unavailable","按键不可用");
    case FarmState::InactiveGame:return tr("Ожидание активного окна Dota","Waiting for Dota focus","等待 Dota 窗口激活");
    case FarmState::MissingHero:return tr("Герой ещё не выбран","No assigned hero","尚未选择英雄");
    case FarmState::Dead:return tr("Герой погиб или данные недоступны","Hero dead or unavailable","英雄死亡或数据不可用");
    case FarmState::Channeling:return tr("Телепорт / контроль — ожидание","Channeling / stunned — waiting","正在施法或被控制");
    case FarmState::UserBusy:return tr("Пауза: магазин или ручное управление мышью","Paused: shop / manual mouse control","暂停：商店或手动鼠标操作");
    case FarmState::PendingHit:return tr("Приказ отправлен — ожидание попадания","Order sent — waiting for impact","指令已发送，等待命中");
    case FarmState::Windup:return tr("Не прерываю замах героя","Waiting for current attack point","等待当前攻击前摇完成");
    case FarmState::NoCreeps:return tr("В радиусе нет подходящих крипов","No eligible creeps in radius","范围内无适合的小兵");
    case FarmState::Offscreen:return tr("Крипы вне экрана — наведи камеру","Creeps off screen — move camera","小兵不在屏幕上，请移动镜头");
    case FarmState::WaitingHealth:return tr("Ожидание HP для добивания / прогноза","Waiting for last-hit HP / valid forecast","等待补刀血量或有效预测");
    case FarmState::Ready:return tr("Выдана атака по крипу","Attack order issued","已发送攻击指令");
    case FarmState::InputRejected:return tr("Игровой ввод отклонён — проверь окно и привязки","Input rejected — check window and bindings","输入被拒绝，请检查窗口与按键");
    }return "";
}
void Dashboard::persist_game(){settings_.game=game::config_json(game_.config());persist();}
void Dashboard::players(){
    auto world=game_.snapshot();
    if(!world.ready){ui::wrapped(world.error.c_str(),ui::red);return;}
    ui::label(tr("ДАННЫЕ ИЗ КЛИЕНТА","LIVE CLIENT DATA","客户端实时数据"),ui::green,ui::caption);
    ImGui::Spacing();
    int shown=0;
    for(const auto& hero:world.units){
        if(!hero.hero||hero.illusion||hero.secondary||!ui::matches(ui::humanize(hero.name)+" "+hero.name,search_))continue;
        shown++;ImGui::PushID(hero.index);
        ui::begin_card("hero",ImVec2(0,0));
        auto short_name=hero.name.starts_with("npc_dota_hero_")?hero.name.substr(14):hero.name;
        icon("heroes",short_name,ImVec2(52,52),ui::hero);ImGui::SameLine(0,14);
        ImGui::BeginGroup();ui::label(ui::humanize(hero.name).c_str(),hero.team==world.local_team?ui::green:ui::red,ui::bold);
        std::string status=hero.index==world.local_index?tr("Ваш герой","Your hero","你的英雄"):hero.team==world.local_team?tr("Союзник","Ally","友军"):tr("Противник","Enemy","敌军");
        if(hero.dormant)status+=tr(" / последние данные"," / last known data"," / 上次数据");ui::label(status.c_str(),ui::muted,ui::caption);ImGui::EndGroup();
        ImGui::Spacing();
        ui::row(tr("Здоровье / мана","Health / mana","生命值 / 魔法值"),std::to_string(hero.health)+" / "+std::to_string(hero.max_health)+"    "+std::to_string(static_cast<int>(hero.mana)));
        ui::row(tr("Уровень / броня / маг. рез.","Level / armor / magic res","等级 / 护甲 / 魔抗"),std::to_string(hero.level)+"   /   "+std::to_string(static_cast<int>(hero.armor))+"   /   "+std::to_string(static_cast<int>(hero.magic_resist))+"%");
        ImGui::Spacing();
        ui::label(tr("ПРЕДМЕТЫ","ITEMS","物品"),ui::muted,ui::caption);
        int count=0;for(const auto& item:hero.items){
            if(item.slot>8&&item.slot!=15)continue;if(count++>0)ImGui::SameLine(0,6);
            icon("items",item.name.starts_with("item_")?item.name.substr(5):item.name,ImVec2(40,30),ui::bag);
            if(ImGui::IsItemHovered()){ImGui::BeginTooltip();ui::label(item_name(item.name).c_str());ImGui::Text("%.1f s",item.cooldown);ImGui::EndTooltip();}
        }
        if(count==0)ui::label(tr("Предметы не получены","No item data received","尚未收到物品数据"),ui::muted);
        ImGui::Spacing();
        ui::label(tr("СПОСОБНОСТИ","ABILITIES","技能"),ui::muted,ui::caption);
        count=0;for(const auto& ability:hero.abilities){
            if(ability.hidden||ability.name.starts_with("special_bonus")||ability.name=="generic_hidden"||count>=8)continue;if(count++>0)ImGui::SameLine(0,6);
            icon("abilities",ability.name,ImVec2(32,32),ui::bolt);
            if(ImGui::IsItemHovered()){ImGui::BeginTooltip();ui::label(skill_name(ability.name,Json{{"name",hero.name}}).c_str());ImGui::Text("%d   /   %.1f s",ability.level,ability.cooldown);ImGui::EndTooltip();}
        }
        ui::end_card();ImGui::Spacing();ImGui::PopID();
    }
    if(!shown)ui::wrapped(tr("Герои ещё не загружены.","Heroes have not loaded yet.","英雄尚未加载。"));
}
void Dashboard::draw_world_map(const game::World& world,ImDrawList* draw,ImVec2 origin,float size){
    const auto to_map=[&](const game::Vec3& p){return ImVec2(origin.x+(.5f+p.x/18000)*size,origin.y+(.5f-p.y/18000)*size);};
    draw->AddRectFilled(origin,ImVec2(origin.x+size,origin.y+size),IM_COL32(18,22,28,230),9);
    if(auto texture=assets_.get("maps","terrain"))draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(texture)),origin,ImVec2(origin.x+size,origin.y+size),ImVec2(0,0),ImVec2(1,1),IM_COL32(220,220,220,255),9);
    draw->AddRect(origin,ImVec2(origin.x+size,origin.y+size),ui::border,9);
    draw->PushClipRect(origin,ImVec2(origin.x+size,origin.y+size),true);
    for(const auto& unit:world.units){
        if(!unit.alive||unit.health<=0||unit.illusion||unit.secondary)continue;
        auto point=to_map(unit.position);
        if(unit.tower){
            auto color=unit.team==world.local_team?IM_COL32(76,193,144,200):IM_COL32(225,59,72,200);
            draw->AddRectFilled(ImVec2(point.x-3,point.y-3),ImVec2(point.x+3,point.y+3),color,1);
        }else if(unit.creep&&!unit.roshan){
            auto color=unit.dormant?ui::muted:unit.team==world.local_team?ui::green:unit.team==4?IM_COL32(173,146,95,200):ui::red;
            draw->AddCircleFilled(point,1.3f,color);
        }else if(unit.roshan){
            draw->AddCircleFilled(point,5.0f,ui::amber);
            draw->AddCircle(point,7.0f,ui::red,16,1.6f);
        }
    }
    for(const auto& rune:world.runes){
        auto point=to_map(rune.position);
        draw->AddCircleFilled(point,3.5f,rune_color(rune.type));
        draw->AddCircle(point,4.5f,ui::white,12,1.0f);
    }
    for(const auto& unit:world.units){
        if(!unit.ward||!unit.alive||unit.dormant)continue;
        auto point=to_map(unit.position);
        bool sentry=unit.name.find("sentry")!=std::string::npos;
        auto fill=sentry?IM_COL32(72,186,245,235):IM_COL32(245,204,76,235);
        auto ring=unit.team==world.local_team?ui::green:ui::red;
        draw->AddCircleFilled(point,4.0f,fill);
        draw->AddCircle(point,5.5f,ring,16,1.5f);
    }
    for(const auto& unit:world.units)if(unit.hero&&unit.alive&&unit.health>0&&!unit.illusion&&!unit.secondary){
        auto point=to_map(unit.position);float half=unit.index==world.local_index?10.5f:9.0f;
        auto short_name=unit.name.starts_with("npc_dota_hero_")?unit.name.substr(14):unit.name;
        auto texture=assets_.get("hero_icons",short_name);
        if(!texture)texture=assets_.get("heroes",short_name);
        auto color=unit.dormant?ui::muted:unit.index==world.local_index?ui::white:unit.team==world.local_team?ui::green:ui::red;
        draw->AddRectFilled(ImVec2(point.x-half-2,point.y-half-2),ImVec2(point.x+half+2,point.y+half+2),color,4);
        if(texture)draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(texture)),ImVec2(point.x-half,point.y-half),ImVec2(point.x+half,point.y+half),ImVec2(0,0),ImVec2(1,1),unit.dormant?IM_COL32(150,150,150,180):ui::white,3);
        else{auto initials=short_name.substr(0,2);for(auto& ch:initials)ch=static_cast<char>(toupper(static_cast<unsigned char>(ch)));draw->AddText(ImVec2(point.x-half+2,point.y-half+2),IM_COL32(15,18,22,255),initials.c_str());}
        if(unit.dormant)draw->AddText(ImVec2(point.x+half-4,point.y-half-6),ui::white,"?");
    }
    for(const auto& tp:world.teleports){
        auto start=to_map(tp.start),end=to_map(tp.end);
        ImU32 col=tp.team==world.local_team?ui::green:IM_COL32(250,198,86,255);
        if(std::hypot(end.x-start.x,end.y-start.y)>3.0f)draw_glow_line(draw,start,end,IM_COL32(250,198,86,95),col,2.0f);
        draw->AddCircleFilled(end,9.5f,IM_COL32(250,198,86,48),24);
        draw->AddCircle(end,9.5f,col,24,2.0f);
        if(!tp.hero_name.empty()){
            auto sh=tp.hero_name.starts_with("npc_dota_hero_")?tp.hero_name.substr(14):tp.hero_name;
            if(auto* tex=assets_.get("hero_icons",sh))draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)),ImVec2(end.x-7.5f,end.y-7.5f),ImVec2(end.x+7.5f,end.y+7.5f),ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,3);
        }
        draw_shadow_text(draw,ImGui::GetFont(),11.0f,ImVec2(end.x+9,end.y-13),col,tp.outpost?"OUTP":"TP");
    }
    for(const auto& ev:world.fog_events){
        if(ev.kind=="tp_start"||ev.kind=="tp_end")continue;
        float fade=std::clamp(1.0f-ev.age/std::max(.5f,ev.ttl),0.15f,1.0f);
        int a=static_cast<int>(fade*245.0f);
        auto pt=to_map(ev.position);
        ImU32 col=ev.kind=="smoke"?IM_COL32(178,118,255,a):ev.kind=="roshan"?IM_COL32(250,185,68,a):ev.kind=="blink"?IM_COL32(82,188,255,a):IM_COL32(238,76,88,a);
        draw->AddCircleFilled(pt,8.0f,IM_COL32((col>>0)&255,(col>>8)&255,(col>>16)&255,static_cast<int>(fade*70)),18);
        draw->AddCircle(pt,8.0f,col,18,1.8f);
        if(!ev.hero.empty()){
            if(auto* tex=assets_.get("hero_icons",ev.hero))draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)),ImVec2(pt.x-6.5f,pt.y-6.5f),ImVec2(pt.x+6.5f,pt.y+6.5f),ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,a),3);
        }else if(!ev.icon_kind.empty()&&!ev.icon_name.empty()){
            if(auto* tex=assets_.get(ev.icon_kind,ev.icon_name))draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)),ImVec2(pt.x-6.5f,pt.y-6.5f),ImVec2(pt.x+6.5f,pt.y+6.5f),ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,a),3);
        }
        if(ev.kind=="smoke"||ev.kind=="roshan"){
            draw_shadow_text(draw,ImGui::GetFont(),10.5f,ImVec2(pt.x+9,pt.y-7),col,ev.kind=="smoke"?"SMOKE":"ROSH");
        }
    }
    for(const auto& t:world.thinkers){
        if(t.team==world.local_team)continue;
        auto pt=to_map(t.position);
        draw->AddCircleFilled(pt,6.0f,IM_COL32(235,68,78,90),16);
        draw->AddCircle(pt,6.0f,ui::red,16,1.6f);
    }
    draw->PopClipRect();
}
void Dashboard::game_map(){
    auto world=game_.snapshot();if(!world.ready){ui::wrapped(world.error.c_str(),ui::red);return;}
    int columns=ImGui::GetContentRegionAvail().x>700?2:1;
    if(ImGui::BeginTable("map_layout",columns,ImGuiTableFlags_SizingStretchSame)){
        ImGui::TableNextColumn();
        ui::begin_card("world_map",ImVec2(0,0),tr("Карта, варды, руны и телепорты","Map, Wards, Runes & Teleports","地图、眼位、神符与传送"),ui::globe);
        auto origin=ImGui::GetCursorScreenPos();float size=std::min(380.0f,ImGui::GetContentRegionAvail().x);
        draw_world_map(world,ImGui::GetWindowDrawList(),origin,size);ImGui::Dummy(ImVec2(size,size));
        ui::end_card();
        ImGui::TableNextColumn();
        ui::begin_card("roshan_info",ImVec2(0,0),tr("Рошан, руны и Глиф","Roshan, Runes & Glyph","肉山、神符与防御符文"),ui::clock);
        const game::Unit* rosh=nullptr;
        for(const auto& u:world.units)if(u.roshan&&u.alive){rosh=&u;break;}
        if(rosh)ui::row("Roshan",std::to_string(rosh->health)+" / "+std::to_string(rosh->max_health)+" HP");
        else if(world.roshan_phase>=0)ui::row(tr("Фаза Рошана","Roshan phase","肉山阶段"),world.roshan_phase==0?tr("Жив","Alive","存活"):world.roshan_phase==1?tr("Возрождается (8–11м)","Respawning (8–11m)","重生中"):tr("Окно спавна","Spawn window","刷新窗口"));
        else ui::row("Roshan","—");
        ui::row(tr("Активные руны","Active runes","地图神符"),std::to_string(world.runes.size()));
        if(world.next_rune_type>=0)ui::row(tr("След. руна усиления","Next power rune","下一枚强化神符"),rune_label(world.next_rune_type));
        ui::end_card();
        ImGui::Spacing();
        ui::begin_card("teleports",ImVec2(0,0),tr("Активные телепорты","Active Teleports","正在传送"),ui::bolt);
        if(world.teleports.empty())ui::label(tr("Сейчас телепортов нет","No active teleports","当前没有传送"),ui::muted);
        for(const auto& tp:world.teleports){
            char destination[160];
            std::string who=tp.hero_name.empty()?(tp.outpost?"Outpost":"Teleport"):ui::humanize(tp.hero_name);
            std::snprintf(destination,sizeof destination,"%s  ->  %.0f, %.0f  (%.1fs)",who.c_str(),tp.end.x,tp.end.y,tp.duration);
            ui::label(destination);
        }
        ui::end_card();
        ImGui::EndTable();
    }
}
void Dashboard::draw_hero_annotation(const game::World& world,const game::Unit& hero,ImDrawList* draw,float x,float y,const game::Config& config){
    // Anchored at Dota 2's native healthbar (y) — Umbrella 1:1 clean alignment!
    // Exact HP sits cleanly inside native red HP bar (~y-27*scale); abilities sit flush ABOVE native HP bar (~y-36*scale).
    float scale=std::clamp(config.overlay_scale,.7f,1.6f);
    int alpha=static_cast<int>(std::clamp(config.overlay_opacity,.3f,1.0f)*255.0f);
    auto bg=IM_COL32(14,16,22,alpha);
    auto bar_bg=IM_COL32(30,35,44,std::min(255,alpha+20));
    auto color=hero.dormant?ui::muted:hero.team==world.local_team?ui::green:ui::red;
    ImFont* font=ImGui::GetFont();
    float font_size=std::max(11.0f,13.0f*scale);
    float cd_size=std::max(10.5f,12.5f*scale);
    const game::Unit* local=nullptr;
    for(const auto& u:world.units)if(u.index==world.local_index){local=&u;break;}

    // 1. Crisp Umbrella-style exact HP number centered on Dota's native HP bar (zero clutter!)
    if(config.mana_bars){
        char hp_num[24];
        std::snprintf(hp_num,sizeof hp_num,"%d",hero.health);
        float hfs=std::max(10.0f,11.5f*scale);
        auto ts=font->CalcTextSizeA(hfs,FLT_MAX,0,hp_num);
        draw_shadow_text(draw,font,hfs,ImVec2(x-ts.x*.5f,y-27.5f*scale-ts.y*.5f),ui::white,hp_num);
    }

    // Start abilities cleanly ABOVE Dota's native red HP bar border (zero overlap!)
    float top_y=y-36.0f*scale;

    // 2. Abilities row (directly above native HP bar — clean Umbrella layout with CD sweep, countdown & OOM blue tint)
    float ks_anchor_y=top_y;
    float row_half_w=54.0f*scale;
    if(config.ability_icons){
        std::vector<const game::Ability*> abilities;
        for(const auto& ab:hero.abilities){
            if(abilities.size()>=6)break;
            if(ab.hidden||ab.name.empty()||ab.name=="generic_hidden"||ab.name.starts_with("special_bonus")||
               ab.name.starts_with("ability_lamp")||ab.name.starts_with("ability_capture")||
               ab.name.starts_with("ability_pluck")||ab.name.starts_with("plus_"))continue;
            if(config.cooldowns_only&&ab.cooldown<=.1f&&!ab.casting)continue;
            abilities.push_back(&ab);
        }
        if(!abilities.empty()){
            float aw=22.0f*scale,ah=22.0f*scale,gap=2.0f*scale,pip_h=3.0f*scale;
            float total=static_cast<float>(abilities.size())*aw+static_cast<float>(abilities.size()-1)*gap;
            row_half_w=std::max(row_half_w,total*.5f+4.0f*scale);
            float ax=x-total*.5f;
            float ay=top_y-ah-pip_h-3.0f*scale;
            ks_anchor_y=ay;
            draw->AddRectFilled(ImVec2(ax-3.0f*scale,ay-2.0f*scale),ImVec2(ax+total+3.0f*scale,ay+ah+pip_h+2.0f*scale),bg,4.0f*scale);
            for(size_t i=0;i<abilities.size();i++){
                const auto& ab=*abilities[i];
                float left=ax+static_cast<float>(i)*(aw+gap);
                ImVec2 p0(left,ay),p1(left+aw,ay+ah);
                bool on_cd=ab.cooldown>.1f;
                bool oom=!on_cd&&ab.level>0&&ab.mana_cost>0&&hero.mana+.5f<static_cast<float>(ab.mana_cost);
                ImU32 tint=ab.level<=0?IM_COL32(85,90,100,150):on_cd?IM_COL32(130,130,135,210):oom?IM_COL32(120,165,245,230):IM_COL32_WHITE;
                if(auto* texture=assets_.get("abilities",ab.name))draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(texture)),p0,p1,ImVec2(0,0),ImVec2(1,1),tint,3.0f*scale);
                else draw->AddRectFilled(p0,p1,IM_COL32(34,38,46,alpha),3.0f*scale);
                if(on_cd){
                    // Proportional vertical cooldown curtain
                    float frac=ab.cooldown_max>.2f?std::clamp(ab.cooldown/ab.cooldown_max,0.0f,1.0f):1.0f;
                    draw->AddRectFilled(ImVec2(p0.x,p1.y-ah*frac),p1,IM_COL32(8,10,14,190),2.0f*scale);
                    char cd[16];std::snprintf(cd,sizeof cd,ab.cooldown<10?"%.1f":"%.0f",ab.cooldown);
                    auto ts=font->CalcTextSizeA(cd_size,FLT_MAX,0,cd);
                    draw_shadow_text(draw,font,cd_size,ImVec2(left+(aw-ts.x)*.5f,ay+(ah-ts.y)*.5f),ui::white,cd);
                }else if(oom){
                    draw->AddRectFilled(p0,p1,IM_COL32(18,52,135,125),3.0f*scale);
                    auto ts=font->CalcTextSizeA(cd_size*.82f,FLT_MAX,0,"MP");
                    draw_shadow_text(draw,font,cd_size*.82f,ImVec2(left+(aw-ts.x)*.5f,ay+(ah-ts.y)*.5f),IM_COL32(145,200,255,255),"MP");
                }
                ImU32 edge=ab.casting?ui::red:ab.level<=0?IM_COL32(55,60,70,180):on_cd?IM_COL32(235,148,58,235):oom?ui::blue:IM_COL32(62,70,84,210);
                draw->AddRect(p0,p1,edge,3.0f*scale,0,ab.casting?2.0f:1.1f);
                if(ab.level>0){
                    int pips=std::min(ab.level,4);
                    float pip_w=(aw-2.0f)/4.0f;
                    for(int k=0;k<pips;k++)draw->AddRectFilled(ImVec2(left+1.0f+k*pip_w,p1.y+1.0f),ImVec2(left+k*pip_w+pip_w-1.0f,p1.y+pip_h),ui::amber);
                }
            }
            top_y=ay-4.0f*scale;
        }
    }

    // 3. Items row (stacked neatly above abilities)
    if(config.items){
        std::vector<const game::Ability*> items;
        for(const auto& item:hero.items){
            if(item.slot<0||item.slot>5||items.size()>=6)continue;
            if(config.cooldowns_only&&item.cooldown<=.1f)continue;
            items.push_back(&item);
        }
        if(!items.empty()){
            float iw=24.0f*scale,ih=17.0f*scale,gap=2.0f*scale;
            float total=static_cast<float>(items.size())*iw+static_cast<float>(items.size()-1)*gap;
            row_half_w=std::max(row_half_w,total*.5f+4.0f*scale);
            float ix=x-total*.5f;
            float iy=top_y-ih-3.0f*scale;
            draw->AddRectFilled(ImVec2(ix-3.0f*scale,iy-2.0f*scale),ImVec2(ix+total+3.0f*scale,iy+ih+2.0f*scale),bg,4.0f*scale);
            for(size_t i=0;i<items.size();i++){
                const auto& item=*items[i];
                float left=ix+static_cast<float>(i)*(iw+gap);
                ImVec2 p0(left,iy),p1(left+iw,iy+ih);
                auto short_name=item.name.starts_with("item_")?item.name.substr(5):item.name;
                bool on_cd=item.cooldown>.1f;
                if(auto* texture=assets_.get("items",short_name))draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(texture)),p0,p1,ImVec2(0,0),ImVec2(1,1),on_cd?IM_COL32(130,130,135,210):IM_COL32_WHITE,2.0f*scale);
                else draw->AddRectFilled(p0,p1,IM_COL32(34,38,46,alpha),2.0f*scale);
                if(on_cd){
                    draw->AddRectFilled(p0,p1,IM_COL32(8,10,14,185),2.0f*scale);
                    char cd[16];std::snprintf(cd,sizeof cd,item.cooldown<10?"%.1f":"%.0f",item.cooldown);
                    auto ts=font->CalcTextSizeA(cd_size*.92f,FLT_MAX,0,cd);
                    draw_shadow_text(draw,font,cd_size*.92f,ImVec2(left+(iw-ts.x)*.5f,iy+(ih-ts.y)*.5f),ui::white,cd);
                    draw->AddRect(p0,p1,IM_COL32(235,148,58,230),2.0f*scale,0,1.0f);
                }else if(item.charges>0){
                    char ch[16];std::snprintf(ch,sizeof ch,"%d",item.charges);
                    auto ts=font->CalcTextSizeA(cd_size*.78f,FLT_MAX,0,ch);
                    draw_shadow_text(draw,font,cd_size*.78f,ImVec2(p1.x-ts.x-1.0f,p1.y-ts.y),ui::white,ch);
                }
            }
            top_y=iy-4.0f*scale;
        }
    }

    // 4. Optional custom HP bar & name (OFF by default so we never duplicate Dota's native HP bar!)
    if(config.health_bars){
        float bw=112.0f*scale,bh=5.0f*scale;
        float by=top_y-bh;
        draw->AddRectFilled(ImVec2(x-bw*.5f,by),ImVec2(x+bw*.5f,by+bh),bar_bg,2.0f*scale);
        if(hero.max_health>0){
            float ratio=std::clamp(static_cast<float>(hero.health)/static_cast<float>(hero.max_health),0.0f,1.0f);
            draw->AddRectFilled(ImVec2(x-bw*.5f,by),ImVec2(x-bw*.5f+bw*ratio,by+bh),color,2.0f*scale);
        }
        top_y=by-3.0f*scale;
    }
    if(config.names){
        std::string label=ui::humanize(hero.name);
        if(hero.level>0)label+=" ["+std::to_string(hero.level)+"]";
        auto size=font->CalcTextSizeA(font_size,FLT_MAX,0,label.c_str());
        float pad_x=6.0f*scale,pad_y=2.0f*scale,ph=size.y+pad_y*2;
        float ny=top_y-ph;
        draw->AddRectFilled(ImVec2(x-size.x*.5f-pad_x,ny),ImVec2(x+size.x*.5f+pad_x,ny+ph),bg,4.0f*scale);
        draw->AddText(font,font_size,ImVec2(x-size.x*.5f,ny+pad_y),color,label.c_str());
        top_y=ny-3.0f*scale;
    }

    // 5. Prominent Umbrella-style Enemy Cast Progress Banner (IMPOSSIBLE to miss!)
    if(config.enemy_cast_alert&&hero.team!=world.local_team&&!hero.casting_ability.empty()){
        std::string cname=ui::humanize(hero.casting_ability);
        float cfs=std::max(12.0f,13.5f*scale);
        auto cts=font->CalcTextSizeA(cfs,FLT_MAX,0,cname.c_str());
        float ico=24.0f*scale;
        float bw=std::max(122.0f*scale,ico+cts.x+20.0f*scale);
        float bh=ico+10.0f*scale;
        float bx=x-bw*.5f,by=top_y-bh-2.0f*scale;
        float pulse=.55f+.45f*std::sin(static_cast<float>(ImGui::GetTime())*14.0f);
        ImU32 glow_col=IM_COL32(238,54,70,static_cast<int>(155+95*pulse));
        draw->AddRectFilled(ImVec2(bx-2,by-2),ImVec2(bx+bw+2,by+bh+2),IM_COL32(235,44,62,static_cast<int>(55+45*pulse)),6.0f*scale);
        draw->AddRectFilled(ImVec2(bx,by),ImVec2(bx+bw,by+bh),IM_COL32(18,12,16,242),5.0f*scale);
        draw->AddRect(ImVec2(bx,by),ImVec2(bx+bw,by+bh),glow_col,5.0f*scale,0,1.8f);
        ImVec2 ip0(bx+5*scale,by+4*scale),ip1(ip0.x+ico,ip0.y+ico);
        if(auto* tex=assets_.get("abilities",hero.casting_ability))draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)),ip0,ip1,ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,3.5f*scale);
        else draw->AddRectFilled(ip0,ip1,ui::red,3.5f*scale);
        draw_shadow_text(draw,font,cfs,ImVec2(ip1.x+6*scale,by+4*scale),ui::white,cname.c_str());
        // Animated cast progress bar along bottom of cast card
        float bar_x0=ip1.x+6*scale,bar_x1=bx+bw-6*scale,bar_y0=by+bh-7*scale,bar_y1=by+bh-3.5f*scale;
        draw->AddRectFilled(ImVec2(bar_x0,bar_y0),ImVec2(bar_x1,bar_y1),IM_COL32(48,22,28,220),2.0f);
        float prog=std::fmod(static_cast<float>(ImGui::GetTime())*1.4f,1.0f);
        draw->AddRectFilled(ImVec2(bar_x0,bar_y0),ImVec2(bar_x0+(bar_x1-bar_x0)*std::max(.2f,prog),bar_y1),IM_COL32(250,92,72,255),2.0f);
        top_y=by-4.0f*scale;
    }

    // 6. Status badge above everything (STUN / HEX / SILENCE / BKB / INVIS / SMOKE)
    if(config.hero_status_badges){
        std::string badge;ImU32 badge_col=ui::amber;
        if(game::unit_has_state(hero.unit_state,5)){badge="STUN";badge_col=ui::amber;}
        else if(game::unit_has_state(hero.unit_state,6)){badge="HEX";badge_col=IM_COL32(195,120,255,255);}
        else if(game::unit_has_state(hero.unit_state,3)){badge="SILENCE";badge_col=IM_COL32(235,105,180,255);}
        else if(hero.bkb||game::unit_has_state(hero.unit_state,9)){badge="BKB";badge_col=ui::amber;}
        else if(game::unit_has_state(hero.unit_state,7)){badge="INVIS";badge_col=ui::blue;}
        else if(hero.smoked){badge="SMOKE";badge_col=IM_COL32(160,120,245,255);}
        if(!badge.empty()){
            auto bs=font->CalcTextSizeA(cd_size*.92f,FLT_MAX,0,badge.c_str());
            float pw=bs.x+10.0f*scale,ph=bs.y+4.0f*scale;
            float by=top_y-ph;
            draw->AddRectFilled(ImVec2(x-pw*.5f,by),ImVec2(x+pw*.5f,by+ph),bg,4.0f*scale);
            draw->AddRect(ImVec2(x-pw*.5f,by),ImVec2(x+pw*.5f,by+ph),badge_col,4.0f*scale);
            draw->AddText(font,cd_size*.92f,ImVec2(x-bs.x*.5f,by+2.0f*scale),badge_col,badge.c_str());
        }
    }

    // 7. Kill Indicator badge positioned cleanly on the right below level box (Umbrella style!)
    if(config.kill_indicator&&local&&hero.team!=local->team){
        auto plan=game::evaluate_kill_steal(*local,hero);
        if(plan.valid){
            float ks=19.0f*scale;
            float kx=x+56.0f*scale,ky=y-14.0f*scale;
            ImU32 kcol=plan.lethal?ui::green:ui::amber;
            draw->AddRectFilled(ImVec2(kx-1.5f,ky-1.5f),ImVec2(kx+ks+1.5f,ky+ks+1.5f),kcol,4.0f*scale);
            auto iname=plan.item_name.starts_with("item_")?plan.item_name.substr(5):plan.item_name;
            if(auto* itex=assets_.get("items",iname))draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(itex)),ImVec2(kx,ky),ImVec2(kx+ks,ky+ks),ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,3.0f*scale);
            char kt[24];
            if(plan.lethal)std::snprintf(kt,sizeof kt,"KILL");
            else std::snprintf(kt,sizeof kt,"+%.0f",std::min(999.0f,plan.deficit));
            auto kts=font->CalcTextSizeA(cd_size*.85f,FLT_MAX,0,kt);
            draw_shadow_text(draw,font,cd_size*.85f,ImVec2(kx+(ks-kts.x)*.5f,ky+ks+1.5f*scale),kcol,kt);
        }
    }
    (void)ks_anchor_y;(void)row_half_w;
}
void Dashboard::draw_game_overlay(float width,float height){
    // Live per-frame sync of view matrix & visible unit origins -> smooth 60-144 FPS with zero camera trail!
    auto world=game_.snapshot_live();
    auto cfg=game_.config();
    auto status=game_.status();
    if(!world.ready||!cfg.overlay)return;
    auto* draw=ImGui::GetBackgroundDrawList();
    int alpha=static_cast<int>(std::clamp(cfg.overlay_opacity,.3f,1.0f)*255.0f);
    const game::Unit* local=nullptr;for(const auto& unit:world.units)if(unit.index==world.local_index)local=&unit;

    // Smooth, eye-friendly 3D Ground Range Rings (72 segments, soft opacity)
    if(local&&local->alive&&!local->dormant){
        if(cfg.range_attack&&local->attack_range>80)draw_world_circle(world,local->position,local->attack_range+local->hull,width,height,draw,IM_COL32(110,205,165,95),1.25f,72);
        if(cfg.range_blink&&has_blink(*local))draw_world_circle(world,local->position,1200.0f,width,height,draw,IM_COL32(95,175,245,95),1.25f,72);
        if(cfg.range_xp)draw_world_circle(world,local->position,1500.0f,width,height,draw,IM_COL32(235,190,95,75),1.1f,72);
        if(cfg.visible_by_enemy&&status.visible_to_enemy){
            ImU32 vcol=status.visible_via_truesight?IM_COL32(82,192,255,155):IM_COL32(235,88,96,135);
            draw_world_circle(world,local->position,96.0f,width,height,draw,vcol,1.6f,48);
        }
    }

    // World entities, 3D rings, annotations, thinkers, runes & teleports (drawn UNDER minimap & HUD)
    for(const auto& unit:world.units){
        if(cfg.range_towers&&unit.tower&&unit.alive&&!unit.dormant){
            // Real Dota 2 tower attack reach = m_iAttackRange (700) + tower hull (~144) + target hero hull (24) = ~868!
            float trange=unit.attack_range>200.0f?(unit.attack_range+(unit.hull>20.0f?unit.hull:144.0f)+24.0f):868.0f;
            ImU32 tcol=unit.team==world.local_team?IM_COL32(82,190,148,70):IM_COL32(232,76,86,145);
            ImU32 tglow=unit.team==world.local_team?IM_COL32(82,190,148,18):IM_COL32(232,76,86,32);
            draw_world_circle(world,unit.position,trange,width,height,draw,tglow,3.0f,84);
            draw_world_circle(world,unit.position,trange,width,height,draw,tcol,1.3f,84);
        }
        if(cfg.range_wards&&unit.ward&&unit.alive&&!unit.dormant){
            bool sentry=unit.name.find("sentry")!=std::string::npos;
            draw_world_circle(world,unit.position,sentry?1050.0f:1600.0f,width,height,draw,sentry?IM_COL32(72,186,245,95):IM_COL32(245,204,76,85),1.2f,64);
        }
        float x=0,y=0;
        auto point=unit.position;
        if(unit.hero)point.z+=(unit.healthbar_offset>60?static_cast<float>(unit.healthbar_offset):205.0f);
        else point.z+=32.0f;
        if(!game::project(world,point,width,height,x,y))continue;
        if(game::overlay_hero(unit)&&cfg.heroes&&unit.index!=world.local_index){
            bool ally=unit.team==world.local_team;
            if((ally&&!cfg.show_allies)||(!ally&&!cfg.show_enemies))continue;
            if(cfg.enemy_cast_alert&&!ally&&!unit.casting_ability.empty()){
                // Pulsing danger ring around casting enemy + bright laser beam to targeted ally!
                draw_world_circle_filled(world,unit.position,135.0f,width,height,draw,IM_COL32(235,54,68,42),IM_COL32(250,74,86,230),2.2f,44);
                const game::Unit* aimed_ally=nullptr;
                float best_d=3200.0f;
                for(const auto& a:world.units){
                    if(!a.hero||!a.alive||a.dormant||a.team!=world.local_team)continue;
                    if(a.assassinated&&unit.casting_ability.find("assassinate")!=std::string::npos){aimed_ally=&a;break;}
                    if(game::is_unit_target_spell(unit.casting_ability)&&game::enemy_facing_target(unit,a,55.0f)){
                        float d=game::distance(unit.position,a.position);
                        if(d<best_d){best_d=d;aimed_ally=&a;}
                    }
                }
                if(aimed_ally){
                    float cx=0,cy=0,tx=0,ty=0;
                    auto p0=unit.position;p0.z+=70.0f;
                    auto p1=aimed_ally->position;p1.z+=70.0f;
                    if(game::project_unclipped(world,p0,width,height,cx,cy)&&game::project_unclipped(world,p1,width,height,tx,ty)){
                        draw_glow_line(draw,ImVec2(cx,cy),ImVec2(tx,ty),IM_COL32(235,48,66,95),IM_COL32(255,96,108,245),2.4f);
                        draw->AddCircle(ImVec2(tx,ty),22.0f,IM_COL32(255,82,94,235),28,2.2f);
                        draw->AddCircleFilled(ImVec2(tx,ty),5.0f,IM_COL32(255,220,90,255),16);
                    }
                }
            }
            draw_hero_annotation(world,unit,draw,x,y,cfg);
        }
        if(cfg.wards&&unit.ward&&unit.alive&&!unit.dormant){
            bool sentry=unit.name.find("sentry")!=std::string::npos;
            auto color=sentry?IM_COL32(72,186,245,235):IM_COL32(245,204,76,235);
            auto ring=unit.team==world.local_team?ui::green:ui::red;
            draw->AddCircle(ImVec2(x,y),11,ring,24,1.6f);
            draw->AddCircleFilled(ImVec2(x,y),4,color);
            bool exposed=unit.team==world.local_team&&unit.true_sight;
            const char* tag=exposed?"SENTRY!":sentry?"SEN":"OBS";
            auto ts=ImGui::CalcTextSize(tag);
            draw->AddRectFilled(ImVec2(x-ts.x*.5f-5,y-28),ImVec2(x+ts.x*.5f+5,y-12),IM_COL32(15,18,22,alpha),3);
            draw->AddText(ImVec2(x-ts.x*.5f,y-27),exposed?ui::red:color,tag);
        }
        if(cfg.markers&&local&&unit.creep&&!unit.roshan&&unit.alive&&!unit.dormant&&game::distance(local->position,unit.position)<cfg.farm_radius){
            auto forecast=game::forecast_hit(*local,unit,cfg);
            if(forecast.lethal&&(unit.team!=world.local_team||(cfg.deny&&unit.health*2<=unit.max_health))){
                auto color=unit.team==world.local_team?ui::green:ui::red;
                draw->AddCircle(ImVec2(x,y),9.5f,color,24,1.6f);
                char timing[96];std::snprintf(timing,sizeof timing,"<= %.0f HP  %.0fms",std::floor(forecast.threshold),forecast.impact*1000);
                auto ts=ImGui::CalcTextSize(timing);
                draw->AddRectFilled(ImVec2(x-ts.x*.5f-5,y-28),ImVec2(x+ts.x*.5f+5,y-10),IM_COL32(15,18,22,alpha),3);
                draw->AddText(ImVec2(x-ts.x*.5f,y-26),color,timing);
            }
        }
    }
    // Enemy AoE ground thinker warnings (translucent danger dome + bright outline + icon + bold label)
    if(cfg.enemy_cast_alert)for(const auto& t:world.thinkers){
        if(t.team==world.local_team)continue;
        draw_world_circle_filled(world,t.position,t.radius,width,height,draw,IM_COL32(235,48,68,46),IM_COL32(255,74,88,230),2.4f,56);
        float x=0,y=0;auto p=t.position;p.z+=28;
        if(game::project(world,p,width,height,x,y)){
            auto ts=ImGui::CalcTextSize(t.name.c_str());
            draw->AddRectFilled(ImVec2(x-ts.x*.5f-8,y-13),ImVec2(x+ts.x*.5f+8,y+10),IM_COL32(20,10,14,235),5);
            draw->AddRect(ImVec2(x-ts.x*.5f-8,y-13),ImVec2(x+ts.x*.5f+8,y+10),ui::red,5,0,1.5f);
            draw_shadow_text(draw,ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(x-ts.x*.5f,y-10),ui::white,t.name.c_str());
        }
    }
    // Live Fog-of-War & AoE Spell Indicators — crisp Umbrella design (zero flat pink blobs, zero empty black circles!)
    if(cfg.maphack_particles)for(const auto& ev:world.fog_events){
        if(ev.kind=="tp_start"||ev.kind=="tp_end")continue;
        if(ev.icon_name.empty()&&ev.hero.empty())continue;
        float frac=std::clamp(1.0f-ev.age/std::max(.5f,ev.ttl),0.0f,1.0f);
        int a=static_cast<int>(frac*245.0f);
        if(a<24)continue;
        ImU32 accent=ev.kind=="smoke"?IM_COL32(178,118,255,a):ev.kind=="roshan"?IM_COL32(250,188,68,a):ev.kind=="blink"?IM_COL32(82,192,255,a):IM_COL32(242,84,96,a);
        // Very subtle ground AoE tint (alpha 16!) + crisp double ring ONLY for true AoE spells (>=150 radius)
        if(ev.radius>=150.0f){
            ImU32 fill=IM_COL32((accent>>0)&255,(accent>>8)&255,(accent>>16)&255,static_cast<int>(frac*16.0f));
            ImU32 ring=IM_COL32((accent>>0)&255,(accent>>8)&255,(accent>>16)&255,static_cast<int>(frac*180.0f));
            draw_world_circle_filled(world,ev.position,ev.radius,width,height,draw,fill,ring,1.4f,64);
        }
        float sx=0,sy=0,tx=0,ty=0;
        auto p0=ev.position;p0.z+=36.0f;
        if(ev.has_target&&game::project_unclipped(world,p0,width,height,sx,sy)){
            auto p1=ev.target;p1.z+=36.0f;
            if(game::project_unclipped(world,p1,width,height,tx,ty)){
                ImU32 lglow=IM_COL32((accent>>0)&255,(accent>>8)&255,(accent>>16)&255,static_cast<int>(frac*65.0f));
                draw_glow_line(draw,ImVec2(sx,sy),ImVec2(tx,ty),lglow,accent,2.0f);
            }
        }
        if(game::project(world,p0,width,height,sx,sy)){
            ID3D11ShaderResourceView* tex=nullptr;
            if(!ev.icon_kind.empty()&&!ev.icon_name.empty())tex=assets_.get(ev.icon_kind,ev.icon_name);
            bool used_hero_fallback=false;
            if(!tex&&!ev.hero.empty()){tex=assets_.get("hero_icons",ev.hero);used_hero_fallback=true;}
            if(!tex)continue; // Never render an ugly empty black disc!
            float r=20.0f;
            // Subtle shadow + crisp dark emblem disc
            draw->AddCircleFilled(ImVec2(sx,sy+2),r+1.5f,IM_COL32(0,0,0,static_cast<int>(frac*110.0f)),32);
            draw->AddCircleFilled(ImVec2(sx,sy),r,IM_COL32(14,16,22,std::min(235,a)),32);
            draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)),ImVec2(sx-14,sy-14),ImVec2(sx+14,sy+14),ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,a),14);
            draw_radial_ring(draw,ImVec2(sx,sy),r+1.0f,frac,IM_COL32(42,46,58,static_cast<int>(frac*120.0f)),accent,2.3f);
            // Small hero portrait badge tucked cleanly at top-right when center shows an ability/item icon
            if(!ev.hero.empty()&&!used_hero_fallback&&ev.icon_kind!="hero_icons"){
                if(auto* htex=assets_.get("hero_icons",ev.hero)){
                    draw->AddCircleFilled(ImVec2(sx+14,sy-14),9.5f,IM_COL32(14,16,22,a),20);
                    draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(htex)),ImVec2(sx+6.5f,sy-21.5f),ImVec2(sx+21.5f,sy-6.5f),ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,a),7.5f);
                    draw->AddCircle(ImVec2(sx+14,sy-14),9.5f,accent,20,1.2f);
                }
            }
            char lbl[64];
            float rem=std::max(0.0f,ev.ttl-ev.age);
            std::snprintf(lbl,sizeof lbl,"%s  %.1fs",ev.label.c_str(),rem);
            ImFont* font=ImGui::GetFont();
            auto ts=font->CalcTextSizeA(12.0f,FLT_MAX,0,lbl);
            float px0=sx-ts.x*.5f-7.0f,py0=sy+r+4.0f,px1=sx+ts.x*.5f+7.0f,py1=py0+ts.y+4.0f;
            draw->AddRectFilled(ImVec2(px0,py0),ImVec2(px1,py1),IM_COL32(14,16,22,std::min(220,a)),4.0f);
            draw->AddRect(ImVec2(px0,py0),ImVec2(px1,py1),IM_COL32((accent>>0)&255,(accent>>8)&255,(accent>>16)&255,static_cast<int>(frac*110.0f)),4.0f,0,1.0f);
            draw_shadow_text(draw,font,12.0f,ImVec2(sx-ts.x*.5f,py0+2.0f),IM_COL32(246,248,252,a),lbl);
        }
    }
    // Live 3D Tracking & Linear Spell Projectiles (Hook, Arrow, Assassinate, Storm Hammer, Dragon Slave, etc.)
    if(cfg.projectiles)for(const auto& pr:world.projectiles){
        if(pr.team!=0&&pr.team==world.local_team)continue;
        float x0=0,y0=0,x1=0,y1=0;
        auto p0=pr.position;p0.z+=45.0f;
        auto p1=pr.end;p1.z+=45.0f;
        if(game::project_unclipped(world,p0,width,height,x0,y0)&&game::project_unclipped(world,p1,width,height,x1,y1)){
            ImU32 glow=pr.linear?IM_COL32(250,152,48,85):IM_COL32(245,52,72,95);
            ImU32 core=pr.linear?IM_COL32(255,198,86,240):IM_COL32(255,90,104,245);
            draw_glow_line(draw,ImVec2(x0,y0),ImVec2(x1,y1),glow,core,2.2f);
            draw->AddCircleFilled(ImVec2(x0,y0),5.5f,core,16);
            draw->AddCircle(ImVec2(x1,y1),13.0f,core,24,1.8f);
        }
    }
    if(cfg.rune_markers)for(const auto& rune:world.runes){
        float x=0,y=0;auto rp=rune.position;rp.z+=30;
        if(!game::project(world,rp,width,height,x,y))continue;
        auto col=rune_color(rune.type);
        const char* lbl=rune_label(rune.type);
        auto ts=ImGui::CalcTextSize(lbl);
        draw->AddCircle(ImVec2(x,y),12,col,24,1.6f);
        draw->AddRectFilled(ImVec2(x-ts.x*.5f-6,y-30),ImVec2(x+ts.x*.5f+6,y-13),IM_COL32(15,18,22,alpha),4);
        draw->AddText(ImVec2(x-ts.x*.5f,y-29),col,lbl);
    }
    if(cfg.teleports)for(const auto& tp:world.teleports){
        ImU32 tcol=tp.team==world.local_team?ui::green:IM_COL32(252,198,74,235);
        ImU32 tfill=tp.team==world.local_team?IM_COL32(76,193,144,20):IM_COL32(252,198,74,22);
        draw_world_circle_filled(world,tp.end,125.0f,width,height,draw,tfill,tcol,1.8f,48);
        float ex=0,ey=0,sx=0,sy=0;
        auto end=tp.end;end.z+=30;
        if(game::project_unclipped(world,end,width,height,ex,ey)){
            auto start=tp.start;start.z+=30;
            if(game::distance(tp.start,tp.end)>120.0f&&game::project_unclipped(world,start,width,height,sx,sy))draw_glow_line(draw,ImVec2(sx,sy),ImVec2(ex,ey),IM_COL32(252,198,74,70),tcol,2.2f);
        }
        if(game::project(world,end,width,height,ex,ey)){
            // Circular Hero/TP badge at destination
            draw->AddCircleFilled(ImVec2(ex,ey-34),19.0f,IM_COL32(14,16,22,235),28);
            ID3D11ShaderResourceView* tex=nullptr;
            if(!tp.hero_name.empty()){
                auto sh=tp.hero_name.starts_with("npc_dota_hero_")?tp.hero_name.substr(14):tp.hero_name;
                tex=assets_.get("hero_icons",sh);
            }
            if(!tex)tex=assets_.get("items","tpscroll");
            if(tex)draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)),ImVec2(ex-14,ey-48),ImVec2(ex+14,ey-20),ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,14);
            draw->AddCircle(ImVec2(ex,ey-34),19.5f,tcol,28,2.2f);
            char label[72];
            auto zone=game::map_zone_name(tp.end,settings_.language!="en");
            if(tp.duration>0&&tp.duration<15)std::snprintf(label,sizeof label,"%s • %s  %.1fs",tp.outpost?"OUTPOST":"TP",zone.c_str(),tp.duration);
            else std::snprintf(label,sizeof label,"%s • %s",tp.outpost?"OUTPOST":"TP",zone.c_str());
            auto ts=ImGui::CalcTextSize(label);
            draw->AddRectFilled(ImVec2(ex-ts.x*.5f-7,ey-12),ImVec2(ex+ts.x*.5f+7,ey+7),IM_COL32(14,16,22,235),4);
            draw->AddRect(ImVec2(ex-ts.x*.5f-7,ey-12),ImVec2(ex+ts.x*.5f+7,ey+7),tcol,4,0,1.2f);
            draw_shadow_text(draw,ImGui::GetFont(),12.5f,ImVec2(ex-ts.x*.5f,ey-10),ui::white,label);
        }
    }
    float right_y=82.0f;
    if(cfg.minimap){
        float size=std::clamp(cfg.map_size,180.0f,360.0f);ImVec2 origin(width-size-32,82);
        draw->AddRectFilled(ImVec2(origin.x-10,origin.y-28),ImVec2(origin.x+size+10,origin.y+size+10),IM_COL32(16,18,24,alpha),10);
        draw->AddRect(ImVec2(origin.x-10,origin.y-28),ImVec2(origin.x+size+10,origin.y+size+10),ui::border,10);
        draw->AddText(ImVec2(origin.x,origin.y-22),ui::muted,"DOTKAXE  •  MAP");
        draw_world_map(world,draw,origin,size);
        right_y=origin.y+size+22.0f;
    }
    // Umbrella-style Right-Side Alert Toast Feed (Casts, TPs, Fog MapHack, Roshan, Auto-Save Dodger!)
    if(cfg.alert_feed&&!world.alerts.empty()){
        float card_w=276.0f,card_h=54.0f,gap=8.0f;
        float rx=width-card_w-22.0f;
        float ry=right_y;
        ImFont* font=ImGui::GetFont();
        for(const auto& al:world.alerts){
            if(ry+card_h>height-120.0f)break;
            float remain=std::clamp(1.0f-al.elapsed/std::max(.5f,al.duration),0.0f,1.0f);
            int ca=static_cast<int>(std::min(1.0f,remain*4.0f)*238.0f);
            ImU32 accent=al.category=="save"?ui::green:al.category=="tp"?IM_COL32(252,198,74,255):al.category=="fog"?IM_COL32(178,118,255,255):al.category=="roshan"?ui::amber:ui::red;
            ImU32 card_bg=IM_COL32(16,18,24,ca);
            draw->AddRectFilled(ImVec2(rx,ry),ImVec2(rx+card_w,ry+card_h),card_bg,7.0f);
            draw->AddRectFilled(ImVec2(rx,ry),ImVec2(rx+4.5f,ry+card_h),accent,7.0f,ImDrawFlags_RoundCornersLeft);
            draw->AddRect(ImVec2(rx,ry),ImVec2(rx+card_w,ry+card_h),IM_COL32((accent>>0)&255,(accent>>8)&255,(accent>>16)&255,ca/2),7.0f,0,1.0f);
            // Primary icon (ability / item / hero)
            float ix=rx+12.0f,iy=ry+9.0f,isz=34.0f;
            ID3D11ShaderResourceView* main_tex=nullptr;
            if(!al.icon_kind.empty()&&!al.icon_name.empty())main_tex=assets_.get(al.icon_kind,al.icon_name);
            if(!main_tex&&!al.hero.empty())main_tex=assets_.get("hero_icons",al.hero);
            if(main_tex)draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(main_tex)),ImVec2(ix,iy),ImVec2(ix+isz,iy+isz),ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,ca),5.0f);
            else draw->AddRectFilled(ImVec2(ix,iy),ImVec2(ix+isz,iy+isz),IM_COL32(36,40,50,ca),5.0f);
            // Hero mini-portrait badge on bottom-right corner of main icon (exact Umbrella Dodger card!)
            if(!al.hero.empty()&&al.icon_kind!="hero_icons"){
                if(auto* htex=assets_.get("hero_icons",al.hero)){
                    draw->AddCircleFilled(ImVec2(ix+isz-3,iy+isz-3),10.0f,IM_COL32(14,16,22,ca),18);
                    draw->AddImageRounded(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(htex)),ImVec2(ix+isz-11,iy+isz-11),ImVec2(ix+isz+5,iy+isz+5),ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,ca),8.0f);
                }
            }
            float tx=ix+isz+12.0f;
            draw_shadow_text(draw,font,14.0f,ImVec2(tx,ry+9.0f),IM_COL32(246,248,252,ca),al.title.c_str());
            draw->AddText(font,12.0f,ImVec2(tx,ry+28.0f),IM_COL32(184,192,206,ca),al.subtitle.c_str());
            // Countdown timer text on top right
            char rem_s[16];std::snprintf(rem_s,sizeof rem_s,"%.1fs",std::max(0.0f,al.duration-al.elapsed));
            auto rts=font->CalcTextSizeA(11.5f,FLT_MAX,0,rem_s);
            draw->AddText(font,11.5f,ImVec2(rx+card_w-rts.x-10.0f,ry+10.0f),accent,rem_s);
            // Smooth bottom progress bar
            draw->AddRectFilled(ImVec2(rx+5.0f,ry+card_h-3.5f),ImVec2(rx+5.0f+(card_w-10.0f)*remain,ry+card_h-1.0f),accent,2.0f);
            ry+=card_h+gap;
        }
    }
    float hud_y=56.0f;
    if(cfg.show_hud){
        auto key=game::hotkey_name(cfg.farm_key);
        bool farm_on=cfg.farm_hold_mode?((GetAsyncKeyState(cfg.farm_key)&0x8000)!=0):cfg.farm;
        std::string title=key+"  "+(cfg.farm_hold_mode?tr("Автодобивание (HOLD)","Auto last hit (HOLD)","自动补刀(按住)"):(farm_on?tr("Автодобивание: ВКЛ","Auto last hit: ON","自动补刀：开"):tr("Автодобивание: ВЫКЛ","Auto last hit: OFF","自动补刀：关")));
        auto state_text=farm_state(status.farm_state,cfg.farm_key);
        float box_h=status.observed_target>=0?82.0f:58.0f;
        draw->AddRectFilled(ImVec2(16,hud_y),ImVec2(430,hud_y+box_h),IM_COL32(15,18,22,alpha),7);
        draw->AddRect(ImVec2(16,hud_y),ImVec2(430,hud_y+box_h),ui::border,7);
        draw->AddText(ImVec2(26,hud_y+9),farm_on?ui::green:ui::muted,title.c_str());
        draw->AddText(ImVec2(26,hud_y+33),ui::white,state_text.c_str());
        if(status.observed_target>=0){char prediction[160];std::snprintf(prediction,sizeof prediction,"HP %.0f / hit %.0f | HP <= %.0f | %.0f ms",status.observed_health,status.hit_damage,status.one_hit_threshold,status.impact_ms);draw->AddText(ImVec2(26,hud_y+58),ui::muted,prediction);}
        hud_y+=box_h+6.0f;
    }
    if(cfg.visible_by_enemy&&status.visible_to_enemy){
        ImU32 vcol=status.visible_via_truesight?ui::blue:ui::red;
        const char* vtxt=status.visible_via_truesight?tr("TRUE SIGHT — ты под обзором!","TRUE SIGHT — revealed!","真视 — 你已被发现！"):tr("ВИДЕН ВРАГУ","VISIBLE BY ENEMY","处于敌方视野");
        draw->AddRectFilled(ImVec2(16,hud_y),ImVec2(276,hud_y+30),IM_COL32(15,18,22,alpha),7);
        draw->AddRect(ImVec2(16,hud_y),ImVec2(276,hud_y+30),vcol,7);
        draw->AddText(ImVec2(26,hud_y+7),vcol,vtxt);
        hud_y+=36.0f;
    }
    if(cfg.roshan_hud){
        const game::Unit* rosh=nullptr;
        for(const auto& u:world.units)if(u.roshan&&u.alive){rosh=&u;break;}
        if(rosh||world.roshan_phase>=0){
            char rline[128];
            if(rosh)std::snprintf(rline,sizeof rline,"ROSHAN  %d / %d HP",rosh->health,rosh->max_health);
            else std::snprintf(rline,sizeof rline,"ROSHAN  %s",world.roshan_phase==0?"ALIVE":world.roshan_phase==1?"DEAD (8-11m)":"WINDOW");
            draw->AddRectFilled(ImVec2(16,hud_y),ImVec2(276,hud_y+30),IM_COL32(15,18,22,alpha),7);
            draw->AddRect(ImVec2(16,hud_y),ImVec2(276,hud_y+30),ui::border,7);
            draw->AddText(ImVec2(26,hud_y+7),rosh?ui::amber:ui::muted,rline);
        }
    }
}
}