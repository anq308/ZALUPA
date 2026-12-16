#pragma once
#include "renderer.hpp"
namespace dx {
class Dashboard;
class GameOverlay {
public:
    explicit GameOverlay(Renderer& renderer):primary_(renderer){}
    ~GameOverlay();
    bool render(Dashboard& view,bool capture_only=false,const std::filesystem::path& capture={},bool vsync=true);
private:
    Renderer& primary_;
    Renderer renderer_;
    HWND overlay_=nullptr,game_=nullptr;
    DWORD game_pid_=0;
    int x_=0,y_=0,width_=0,height_=0;
    bool visible_=false;
    ULONGLONG last_probe_=0;
};
}
