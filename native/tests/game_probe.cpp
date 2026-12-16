#include "game_memory.hpp"
#include "game_runtime.hpp"
#include <fstream>
#include <iostream>
int main(int argc,char** argv){
    dx::game::Reader reader;if(!reader.attach()){std::cerr<<reader.error()<<'\n';return 1;}
    auto world=reader.poll();auto data=dx::game::to_json(world);
    if(argc>1&&std::string(argv[1])=="--attack-once"){
        dx::game::Input input;bool bindings=input.load_bindings();auto window=input.window(world.pid);RECT viewport{};if(window)GetClientRect(window,&viewport);
        dx::game::Config config;config.last_hit=false;config.deny=false;config.farm_radius=20000;
        auto* target=dx::game::choose_farm_target(world,config,static_cast<float>(viewport.right),static_cast<float>(viewport.bottom));
        std::cout<<"bindings="<<bindings<<" matrix="<<world.matrix_valid<<" local="<<world.local_index<<" orders_before="<<world.outgoing_orders<<'\n';
        if(!target){std::cout<<"No on-screen creep in farming radius, no input sent\n";return 0;}
        auto target_name=target->name;bool sent=input.attack(world.pid,target->position,world,true);
        std::cout<<"target="<<target_name<<" input_sent="<<sent<<'\n';
        if(!sent){std::cout<<"Input guard rejected the command or game is not foreground\n";return 0;}
        Sleep(300);auto after=reader.poll();bool stopped=input.stop(world.pid);std::cout<<"orders_after="<<after.outgoing_orders<<" server_orders="<<after.server_orders<<" stopped="<<stopped<<'\n';
        return after.outgoing_orders>world.outgoing_orders?0:3;
    }
    if(argc>1){std::ofstream out(argv[1]);out<<data.dump(2);if(!out)return 2;}
    std::cout<<data.dump(2)<<'\n';return world.ready?0:1;
}
