#include "game_runtime.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
static void require(bool test,const char* message){if(!test)throw std::runtime_error(message);}
int main(){try{
    dx::game::World world;world.ready=true;world.local_index=1;world.local_team=2;
    dx::game::Unit local;local.index=1;local.hero=true;local.alive=true;local.team=2;local.health=100;local.max_health=100;local.damage_min=60;
    dx::game::Unit creep;creep.index=2;creep.creep=true;creep.alive=true;creep.team=3;creep.health=40;creep.max_health=500;creep.position={100,0,0};
    world.units={local,creep};dx::game::Config config;
    require(dx::game::combo_sequence(config,"npc_dota_hero_magnataur")=="R!,Q,E","Magnus template belongs to Magnus");
    require(dx::game::combo_sequence(config,"npc_dota_hero_zuus").empty(),"Never apply Magnus combo to Zeus");
    config.combo_profiles["npc_dota_hero_zuus"]="W,Q,R!";
    require(dx::game::combo_sequence(config,"npc_dota_hero_zuus")=="W,Q,R!","Keep per-hero custom combo");
    require(dx::game::combo_sequence(config,"npc_dota_hero_magnataur")=="R!,Q,E","Editing another hero does not replace Magnus profile");
    require(dx::game::choose_farm_target(world,config)->index==2,"Select a lethal enemy creep");
    world.units[1].health=300;require(!dx::game::choose_farm_target(world,config),"Do not hit nonlethal creep in last-hit mode");
    config.last_hit=false;require(dx::game::choose_farm_target(world,config),"Continuous farm selects nonlethal creep");
    world.units[1].team=2;require(!dx::game::choose_farm_target(world,config),"Never deny healthy ally");
    world.units[1].health=20;require(dx::game::choose_farm_target(world,config),"Allow lethal deny");
    config.deny=false;require(!dx::game::choose_farm_target(world,config),"Respect deny toggle");
    world.units[1].team=3;world.units[1].dormant=true;require(!dx::game::choose_farm_target(world,config),"Do not target dormant data");
    world.units[1].dormant=false;world.units[0].channeling=true;require(!dx::game::choose_farm_target(world,config),"Never interrupt a local teleport with farm");
    world.units[0].channeling=false;world.units[1].position={5000,0,0};require(!dx::game::choose_farm_target(world,config),"Respect search radius");
    require(dx::game::physical_damage(100,10)<100&&dx::game::physical_damage(100,-10)>100,"Armor calculation");
    {
        using namespace dx::game;
        Unit attacker=local,target=creep;attacker.attack_range=500;attacker.attack_point=.25f;
        Config cfg;target.health=90;target.health_trend=true;target.health_rate=-100;
        auto future=forecast_hit(attacker,target,cfg);
        require(future.valid&&!future.lethal&&future.health<target.health,"Never hit above the one-hit HP threshold even with projected damage");
        target.health=50;target.health_rate=-10;
        require(forecast_hit(attacker,target,cfg).lethal,"Hit when current HP is inside the one-hit threshold");
        target.health=90;target.health_rate=-100;
        cfg.prediction=false;require(!forecast_hit(attacker,target,cfg).lethal,"Prediction toggle uses current HP");
        cfg.prediction=true;target.health_rate=-1000;require(!forecast_hit(attacker,target,cfg).valid,"Reject creep predicted to die before impact");
        target.health_trend=false;target.health=40;
        auto melee=forecast_hit(attacker,target,cfg);attacker.ranged=true;attacker.projectile_speed=500;
        auto ranged=forecast_hit(attacker,target,cfg);require(ranged.impact>melee.impact,"Include projectile travel time");
        attacker.last_attack=10;attacker.simulation_time=10.2f;attacker.attack_period=1;
        require(forecast_hit(attacker,target,cfg).impact>ranged.impact,"Include remaining cooldown");
        attacker.last_attack=1000;attacker.simulation_time=0;
        require(forecast_hit(attacker,target,cfg).valid,"Mismatched client clock must not block farming indefinitely");
        attacker.last_attack=0;attacker.creep_bonus=8;target.team=3;
        float enemy_damage=forecast_hit(attacker,target,cfg).damage;target.team=attacker.team;
        require(forecast_hit(attacker,target,cfg).damage<enemy_damage,"Quelling does not increase deny damage");
        target.position={4000,0,0};require(!forecast_hit(attacker,target,cfg).valid,"Reject distant forecast");
        Unit hero=local;hero.health=100;require(overlay_hero(hero),"Show living hero");
        hero.alive=false;require(!overlay_hero(hero),"Remove dead hero items");
        hero.alive=true;hero.illusion=true;require(!overlay_hero(hero),"Remove illusion items");
        hero.illusion=false;hero.dormant=true;require(!overlay_hero(hero),"Remove stale world items");
        hero.dormant=false;hero.secondary=true;require(!overlay_hero(hero),"Remove secondary hero copies");
        CombatTracker tracker;World sample;
        auto step=[&](float time,int hp){Unit unit=creep;unit.handle=123;unit.health=hp;sample.units={unit};tracker.update(sample,time);};
        step(0,100);step(.15f,90);require(!sample.units[0].health_trend,"Single burst is not a damage trend");
        step(.3f,80);require(sample.units[0].health_trend&&sample.units[0].health_rate<0,"Repeated damage establishes a trend");
        step(.7f,80);require(!sample.units[0].health_trend,"Stale damage trend expires");
        step(.8f,300);require(!sample.units[0].health_trend,"Healing resets the trend");
        CombatTracker attacks;World fight;
        auto attack_step=[&](float time,float last){Unit unit=local;unit.handle=456;unit.last_attack=last;unit.simulation_time=0;fight.units={unit};attacks.update(fight,time);};
        attack_step(0,100);require(!fight.units[0].attack_clock_known,"First stale timestamp does not start a new cooldown");
        attack_step(.1f,101);require(fight.units[0].attack_clock_known&&fight.units[0].attack_elapsed==0,"Observe a fresh attack despite missing simulation clock");
        attack_step(.5f,101);require(fight.units[0].attack_elapsed>.39f&&fight.units[0].attack_elapsed<.41f,"Advance observed cooldown with monotonic time");
        target=creep;target.health=55;target.health_regen=20;attacker=local;attacker.attack_point=.5f;
        require(!forecast_hit(attacker,target,cfg).lethal,"Regeneration before impact can invalidate a one-hit kill");
        target.health_regen=0;auto exact=forecast_hit(attacker,target,cfg);require(exact.lethal,"Same creep without regeneration is a one-hit target");
        require(exact.damage==60&&exact.threshold==58,"Separate physical hit damage from the conservative HP threshold");
    }
    world.matrix_valid=true;world.matrix={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};float x=0,y=0;
    require(dx::game::project(world,{0,0,0},1000,800,x,y)&&x==500&&y==400,"Project origin to screen center");
    require(!dx::game::project(world,{10,10,0},1000,800,x,y),"Reject offscreen projection");
    world.matrix_valid=false;require(!dx::game::project(world,{0,0,0},1000,800,x,y),"Reject missing matrix");
    {
        using namespace dx::game;
        Config src;
        src.names=false;src.health_bars=false;src.mana_bars=true;src.ability_icons=true;
        src.show_allies=false;src.show_enemies=true;src.show_hud=false;src.wards=false;
        src.farm_key=VK_F5;src.combo_key=VK_F7;src.overlay_scale=1.35f;src.overlay_opacity=.65f;
        src.combo_target_radius=420;src.combo_delay_ms=220;src.safety_damage=5;
        src.combo_profiles["npc_dota_hero_axe"]="item1,Q!,R";
        auto restored=read_config(config_json(src));
        require(!restored.names&&!restored.health_bars&&restored.mana_bars&&restored.ability_icons,"Roundtrip hero visual flags");
        require(!restored.show_allies&&restored.show_enemies&&!restored.show_hud&&!restored.wards,"Roundtrip overlay filter and ward flags");
        require(restored.farm_key==VK_F5&&restored.combo_key==VK_F7,"Roundtrip valid hotkeys");
        require(std::abs(restored.overlay_scale-1.35f)<.001f&&std::abs(restored.overlay_opacity-.65f)<.001f,"Roundtrip overlay appearance");
        require(restored.combo_target_radius==420&&restored.combo_delay_ms==220&&restored.safety_damage==5,"Roundtrip numeric tuning");
        require(combo_sequence(restored,"npc_dota_hero_axe")=="item1,Q!,R","Roundtrip hero combo profile");

        auto clamped=read_config(nlohmann::json{
            {"farm_key",VK_F8},{"combo_key",VK_F9},
            {"overlay_scale",5.0},{"overlay_opacity",0.05},{"combo_delay_ms",5},{"combo_target_radius",9999},{"safety_damage",-4},{"farm_radius",50},{"map_size",999},
            {"combo_profiles",{{"invalid_hero","Q"},{"npc_dota_hero_lion",std::string(220,'Q')}}}
        });
        require(clamped.farm_key==VK_F6&&clamped.combo_key==VK_F10,"Reject reserved F8/F9 hotkeys");
        require(clamped.overlay_scale==1.6f&&clamped.overlay_opacity==.3f&&clamped.combo_delay_ms==50&&clamped.combo_target_radius==800&&clamped.safety_damage==0&&clamped.farm_radius==200&&clamped.map_size==360,"Clamp out-of-range settings");
        require(combo_sequence(clamped,"invalid_hero").empty()&&combo_sequence(clamped,"npc_dota_hero_lion").empty(),"Reject malformed combo profile entries");

        auto collision1=read_config(nlohmann::json{{"farm_key",VK_F10},{"combo_key",VK_F10}});
        require(collision1.farm_key==VK_F10&&collision1.combo_key==VK_F7,"Resolve F10 hotkey collision");
        auto collision2=read_config(nlohmann::json{{"farm_key",VK_F5},{"combo_key",VK_F5}});
        require(collision2.farm_key==VK_F5&&collision2.combo_key==VK_F10,"Resolve non-F10 hotkey collision");

        auto migrated=read_config(nlohmann::json{{"sequence","item1,R!,Q"}});
        require(combo_sequence(migrated,"npc_dota_hero_magnataur")=="item1,R!,Q","Migrate legacy sequence to Magnus");
        require(hotkey_name(VK_F1)=="F1"&&hotkey_name(VK_F6)=="F6"&&hotkey_name(VK_F12)=="F12"&&hotkey_name(0)=="?", "Format function key labels");

        Unit caster=local;caster.mana=100;
        Ability ready_item;ready_item.slot=0;ready_item.name="item_blink";ready_item.cooldown=0;ready_item.mana_cost=0;
        Ability cd_item;cd_item.slot=1;cd_item.name="item_orchid";cd_item.cooldown=3.5f;cd_item.mana_cost=100;
        Ability mana_item;mana_item.slot=2;mana_item.name="item_dagon";mana_item.cooldown=0;mana_item.mana_cost=180;
        caster.items={ready_item,cd_item,mana_item};
        require(combo_step_ready(caster,"item1"),"Ready inventory item passes check");
        require(combo_step_ready(caster,"item1!"),"No-target ready item passes check");
        require(!combo_step_ready(caster,"item2"),"Item on cooldown is skipped");
        require(!combo_step_ready(caster,"item3"),"Item without enough mana is skipped");
        require(!combo_step_ready(caster,"item4"),"Empty inventory slot is skipped");
        require(combo_step_ready(caster,"R!")&&!combo_step_ready(caster,""),"Ability steps pass and empty step is rejected");

        // Camera, ranges, VBE, kill-steal, farm guards and smart auto-save settings roundtrip + clamping
        Config ext;
        ext.camera_enabled=true;ext.camera_distance=1850;ext.camera_pitch=72;ext.camera_disable_fog=false;ext.camera_override_farz=false;
        ext.farm_hold_mode=true;ext.farm_shop_guard=false;ext.farm_mouse_pause_ms=320;ext.cooldowns_only=true;
        ext.visible_by_enemy=false;ext.range_attack=false;ext.range_blink=false;ext.range_xp=true;ext.range_towers=false;ext.range_wards=false;
        ext.roshan_hud=false;ext.rune_markers=false;ext.hero_status_badges=false;
        ext.kill_indicator=false;ext.kill_steal=true;ext.enemy_cast_alert=false;
        ext.auto_save=true;ext.auto_save_heal=false;ext.auto_save_phys=false;ext.auto_save_dispel=false;ext.auto_save_reflect=false;ext.auto_save_bkb=true;ext.auto_save_hp_pct=35;
        auto ext_rt=read_config(config_json(ext));
        require(ext_rt.camera_enabled&&ext_rt.camera_distance==1850&&ext_rt.camera_pitch==72&&!ext_rt.camera_disable_fog&&!ext_rt.camera_override_farz,"Roundtrip camera config");
        require(ext_rt.farm_hold_mode&&!ext_rt.farm_shop_guard&&ext_rt.farm_mouse_pause_ms==320&&ext_rt.cooldowns_only,"Roundtrip farm guard and cooldowns-only config");
        require(!ext_rt.visible_by_enemy&&!ext_rt.range_attack&&!ext_rt.range_blink&&ext_rt.range_xp&&!ext_rt.range_towers&&!ext_rt.range_wards,"Roundtrip 3D range flags");
        require(!ext_rt.roshan_hud&&!ext_rt.rune_markers&&!ext_rt.hero_status_badges,"Roundtrip map and status HUD flags");
        require(!ext_rt.kill_indicator&&ext_rt.kill_steal&&!ext_rt.enemy_cast_alert&&ext_rt.auto_save&&!ext_rt.auto_save_heal&&!ext_rt.auto_save_phys&&!ext_rt.auto_save_dispel&&!ext_rt.auto_save_reflect&&ext_rt.auto_save_bkb&&ext_rt.auto_save_hp_pct==35,"Roundtrip smart auto-save config");
        auto ext_clamp=read_config(nlohmann::json{{"camera_distance",5000},{"camera_pitch",120},{"auto_save_hp_pct",2},{"farm_mouse_pause_ms",2000}});
        require(ext_clamp.camera_distance==3000&&ext_clamp.camera_pitch==85&&ext_clamp.auto_save_hp_pct==5&&ext_clamp.farm_mouse_pause_ms==600,"Clamp camera, farm pause and auto-save limits");

        // Shop & HUD cursor zone guard
        require(cursor_in_ui_zone(1650,400,1920,1080),"Block right-side shop area");
        require(cursor_in_ui_zone(960,950,1920,1080),"Block bottom HUD/quickbuy area");
        require(cursor_in_ui_zone(960,20,1920,1080),"Block top hero bar area");
        require(!cursor_in_ui_zone(960,500,1920,1080),"Allow playable map center");

        // Magic damage & Kill Stealer
        require(std::abs(magical_damage(800,25.0f)-600.0f)<.1f&&std::abs(magical_damage(800,0.25f)-600.0f)<.1f,"Magical resistance handles percent and fraction");
        Unit ks_local=local;ks_local.mana=500;ks_local.position={0,0,0};
        Ability dagon;dagon.slot=2;dagon.name="item_dagon_5";dagon.cooldown=0;dagon.mana_cost=180;
        ks_local.items={dagon};
        Unit enemy=local;enemy.index=9;enemy.team=3;enemy.health=550;enemy.max_health=1500;enemy.magic_resist=25.0f;enemy.position={600,0,0};
        auto kp=evaluate_kill_steal(ks_local,enemy);
        require(kp.valid&&kp.lethal&&kp.in_range&&kp.slot==2,"Lethal Dagon 5 in range");
        enemy.health=800;kp=evaluate_kill_steal(ks_local,enemy);
        require(kp.valid&&!kp.lethal&&std::abs(kp.deficit-200.0f)<1.0f,"Non-lethal deficit calculation");
        enemy.health=400;enemy.bkb=true;
        require(!evaluate_kill_steal(ks_local,enemy).valid,"Reject BKB target for magic kill steal");
        enemy.bkb=false;enemy.unit_state=(1ULL<<8);
        require(!evaluate_kill_steal(ks_local,enemy).valid,"Reject invulnerable target");

        // Threat-aware Smart Auto-Save (NEVER pop Lotus/Manta/BKB on plain right-clicks!)
        World save_world;save_world.ready=true;save_world.local_index=1;save_world.local_team=2;
        Unit low=local;low.health=200;low.max_health=1000;low.mana=400;low.position={0,0,0};
        Ability lotus;lotus.slot=0;lotus.name="item_lotus_orb";lotus.cooldown=0;lotus.mana_cost=75;
        Ability manta;manta.slot=1;manta.name="item_manta";manta.cooldown=0;manta.mana_cost=125;
        Ability bkb;bkb.slot=2;bkb.name="item_black_king_bar";bkb.cooldown=0;bkb.mana_cost=50;
        Ability low_wand;low_wand.slot=3;low_wand.name="item_magic_wand";low_wand.charges=2;
        low.items={lotus,manta,bkb,low_wand};
        Unit attacker_foe=enemy;attacker_foe.bkb=false;attacker_foe.unit_state=0;attacker_foe.attack_range=550;attacker_foe.position={400,0,0};attacker_foe.facing_yaw=180.0f;attacker_foe.casting_ability.clear();
        save_world.units={low,attacker_foe};
        Config save_cfg;save_cfg.auto_save=true;save_cfg.auto_save_hp_pct=25;
        require(choose_auto_save_slot(save_world,save_cfg)==-1,"Right-click attack must NEVER trigger Lotus Orb, Manta, BKB or <3-charge Wand");

        // Add Ghost Scepter -> triggers against physical right-clicker
        Ability ghost;ghost.slot=4;ghost.name="item_ghost";ghost.cooldown=0;
        save_world.units[0].items.push_back(ghost);
        auto phys_save=choose_auto_save_action(save_world,save_cfg);
        require(phys_save.slot==4&&phys_save.item_name=="item_ghost"&&!phys_save.self_target,"Use Ghost Scepter against physical right-click attacker");

        // Enemy casting unit-target Lion Finger while facing local -> triggers Lotus Orb (self-target!) even at full HP
        save_world.units[0].health=1000;
        save_world.units[1].casting_ability="lion_finger_of_death";
        save_world.units[1].facing_yaw=180.0f; // facing from (400,0) toward (0,0)
        auto reflect_save=choose_auto_save_action(save_world,save_cfg);
        require(reflect_save.slot==0&&reflect_save.item_name=="item_lotus_orb"&&reflect_save.self_target,"Reflect unit-target spell with Lotus Orb (self-target)");

        // Same spell cast while facing AWAY (0 deg) -> must NOT waste Lotus Orb
        save_world.units[1].facing_yaw=0.0f;
        require(choose_auto_save_slot(save_world,save_cfg)==-1,"Do not trigger Lotus Orb when enemy faces away");

        // AoE spell (Reverse Polarity) -> NEVER Lotus Orb; BKB only when auto_save_bkb=true
        save_world.units[1].casting_ability="magnataur_reverse_polarity";
        save_world.units[1].facing_yaw=180.0f;
        require(choose_auto_save_slot(save_world,save_cfg)==-1,"Never reflect AoE Reverse Polarity with Lotus Orb and respect BKB opt-in");
        save_cfg.auto_save_bkb=true;
        auto bkb_save=choose_auto_save_action(save_world,save_cfg);
        require(bkb_save.slot==2&&bkb_save.item_name=="item_black_king_bar"&&!bkb_save.self_target,"Trigger BKB against AoE ultimate when explicitly enabled");
        save_cfg.auto_save_bkb=false;

        // Active Silence debuff (bit 3) -> triggers Manta dispel (NOT from right-clicks!)
        save_world.units[1].casting_ability.clear();
        save_world.units[0].unit_state=(1ULL<<3);
        auto dispel_save=choose_auto_save_action(save_world,save_cfg);
        require(dispel_save.slot==1&&dispel_save.item_name=="item_manta"&&!dispel_save.self_target,"Dispel active Silence with Manta");

        // Stunned local hero cannot use items
        save_world.units[0].unit_state=(1ULL<<5);
        require(choose_auto_save_slot(save_world,save_cfg)==-1,"Do not fire save item while stunned");

        // Visible by enemy & TrueSight
        World vbe;vbe.ready=true;vbe.local_index=1;vbe.local_team=2;
        Unit me=local;me.position={0,0,0};
        Unit foe=enemy;foe.bkb=false;foe.unit_state=0;foe.position={1200,0,0};foe.vision_range=1800;
        vbe.units={me,foe};bool via_ts=false;
        require(local_visible_to_enemy(vbe,via_ts)&&!via_ts,"Detect visibility inside enemy hero vision");
        vbe.units[1].dormant=true;
        require(!local_visible_to_enemy(vbe,via_ts),"Ignore dormant enemies for VBE");
        vbe.units[0].true_sight=true;
        require(local_visible_to_enemy(vbe,via_ts)&&via_ts,"Detect TrueSight modifier on local hero");

        // Verify runtime Camera ConVar resolver against local Dota client.dll when installed
        std::filesystem::path dota_client(R"(D:\steam\steamapps\common\dota 2 beta\game\dota\bin\win64\client.dll)");
        if(std::filesystem::exists(dota_client)){
            auto cam=resolve_camera_addresses_from_file(dota_client);
            require(cam.valid()&&cam.farz_cvar&&cam.fog_cvar&&cam.pitch_cvar,"Resolve camera distance, cache, farz, fog and pitch from installed client.dll");
            std::cout<<"Verified installed client.dll camera RVAs: dist=0x"<<std::hex<<cam.distance_cvar<<" cache=0x"<<cam.distance_cache<<" farz=0x"<<cam.farz_cvar<<" fog=0x"<<cam.fog_cvar<<" pitch=0x"<<cam.pitch_cvar<<std::dec<<'\n';
        }
    }
    // Particle MapHack classifier, map zone names & projectile auto-save tests
    {
        using namespace dx::game;
        auto tp=classify_particle(101,"particles/items2_fx/teleport_end.vpcf",{5500,-5200,128},{0,0,0},"npc_dota_hero_pudge",3,true,2);
        require(tp.has_value()&&tp->kind=="tp_end"&&tp->hero=="pudge"&&tp->in_fog,"Classify enemy fog teleport_end particle");
        auto ally_tp=classify_particle(102,"particles/items2_fx/teleport_end.vpcf",{5500,-5200,128},{0,0,0},"npc_dota_hero_sniper",2,false,2);
        require(!ally_tp.has_value(),"Ignore allied teleport particle");
        auto ss=classify_particle(103,"particles/units/heroes/hero_invoker/invoker_sun_strike_team.vpcf",{100,100,128},{0,0,0},"",0,true,2);
        require(ss.has_value()&&ss->kind=="spell"&&ss->hero=="invoker"&&ss->label=="Sun Strike"&&ss->radius==175,"Classify Invoker Sun Strike particle without owner entity");
        auto sh=classify_particle(105,"particles/units/heroes/hero_sniper/sniper_shrapnel.vpcf",{300,400,128},{0,0,0},"",0,true,2);
        require(sh.has_value()&&sh->kind=="spell"&&sh->hero=="sniper"&&sh->label=="Shrapnel"&&sh->icon_kind=="abilities"&&sh->icon_name=="sniper_shrapnel"&&sh->radius==450,"Classify Sniper Shrapnel with real 450 AoE and ability icon");
        auto smk=classify_particle(104,"particles/items_fx/smoke_of_deceit.vpcf",{-2400,1900,128},{0,0,0},"",0,true,2);
        require(smk.has_value()&&smk->kind=="smoke"&&smk->radius==300,"Classify Smoke of Deceit particle");
        require(map_zone_name({-2450,1900,128},false)=="ROSHAN","Map zone Roshan");
        require(map_zone_name({-5600,4800,128},false)=="TOP","Map zone Top");
        require(map_zone_name({5600,-4800,128},false)=="BOT","Map zone Bot");
        require(map_zone_name({200,100,128},false)=="MID","Map zone Mid");

        World pw;pw.local_index=1;pw.local_team=2;
        Unit me;me.index=1;me.hero=true;me.team=2;me.alive=true;me.health=1500;me.max_health=1800;me.mana=500;me.position={0,0,0};
        me.items.push_back({10,0,1,0,75,"item_lotus_orb",0,0,0,0,false,false});
        pw.units.push_back(me);
        Projectile pr;pr.id=7;pr.linear=false;pr.is_attack=false;pr.team=3;pr.target_index=1;pr.name="sniper_assassinate";pr.position={450,0,0};
        pw.projectiles.push_back(pr);
        Config pcfg;pcfg.auto_save=true;pcfg.auto_save_reflect=true;
        auto act=choose_auto_save_action(pw,pcfg);
        require(act.slot==0&&act.item_name=="item_lotus_orb"&&act.self_target,"Reflect incoming non-attack spell tracking projectile with Lotus Orb");
        pw.projectiles.clear();
        pw.units[0].assassinated=true;
        auto act2=choose_auto_save_action(pw,pcfg);
        require(act2.slot==0&&act2.item_name=="item_lotus_orb","Reflect Sniper Assassinate target modifier with Lotus Orb");

        Config scfg;scfg.maphack_particles=false;scfg.projectiles=false;scfg.alert_feed=false;
        auto scfg2=read_config(config_json(scfg));
        require(!scfg2.maphack_particles&&!scfg2.projectiles&&!scfg2.alert_feed,"Serialize and restore maphack_particles, projectiles and alert_feed");
    }
    std::cout<<"PASS: farming, denies, dormant state, channeling, radius, armor, projection, settings, combo, camera resolver, kill-steal, auto-save, VBE, particle maphack, projectiles\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
