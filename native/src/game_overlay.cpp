#include "game_overlay.hpp"
#include "dashboard.hpp"
#include "overlay_window.hpp"
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>

namespace dx {
namespace {
struct Search{DWORD pid;HWND window;};
BOOL CALLBACK find_game(HWND hwnd,LPARAM value){auto* result=reinterpret_cast<Search*>(value);DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);RECT client{};GetClientRect(hwnd,&client);if(pid==result->pid&&IsWindowVisible(hwnd)&&client.right>200&&client.bottom>200&&GetWindow(hwnd,GW_OWNER)==nullptr){result->window=hwnd;return FALSE;}return TRUE;}
LRESULT CALLBACK overlay_proc(HWND hwnd,UINT message,WPARAM w,LPARAM l){if(message==WM_NCHITTEST)return HTTRANSPARENT;if(message==WM_MOUSEACTIVATE)return MA_NOACTIVATE;return DefWindowProcW(hwnd,message,w,l);}
}
GameOverlay::~GameOverlay(){if(overlay_)DestroyWindow(overlay_);}
bool GameOverlay::render(Dashboard& view,bool capture_only,const std::filesystem::path& capture,bool vsync){
    DWORD world_pid=0;int local_idx=-1;bool ov_enabled=false;
    bool world_ready=view.runtime().live_meta(world_pid,local_idx,ov_enabled);
    DWORD foreground=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
    if(!world_ready||!ov_enabled||(!capture_only&&(local_idx<0||foreground!=world_pid))){
        if(overlay_&&visible_){ShowWindow(overlay_,SW_HIDE);visible_=false;}
        return false;
    }
    if(!game_||game_pid_!=world_pid||!IsWindow(game_)){
        Search search{world_pid,nullptr};EnumWindows(find_game,reinterpret_cast<LPARAM>(&search));
        game_=search.window;game_pid_=world_pid;
    }
    if(!game_||IsIconic(game_)){
        if(overlay_&&visible_){ShowWindow(overlay_,SW_HIDE);visible_=false;}
        return false;
    }
    RECT client{};GetClientRect(game_,&client);POINT origin{0,0};ClientToScreen(game_,&origin);
    if(client.right<=0||client.bottom<=0)return false;
    if(!overlay_){
        WNDCLASSEXW wc{};wc.cbSize=sizeof wc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=overlay_proc;wc.lpszClassName=L"DOTKAXE.Overlay";RegisterClassExW(&wc);
        overlay_=create_overlay_window(wc.hInstance,wc.lpszClassName,origin.x,origin.y,client.right,client.bottom);
        if(!overlay_)return false;
        if(!renderer_.initialize(overlay_,&primary_,true)){DestroyWindow(overlay_);overlay_=nullptr;return false;}
        x_=origin.x;y_=origin.y;width_=client.right;height_=client.bottom;visible_=false;last_probe_=0;
    }
    bool bounds_changed=(x_!=origin.x||y_!=origin.y||width_!=client.right||height_!=client.bottom);
    if(width_!=client.right||height_!=client.bottom){width_=client.right;height_=client.bottom;renderer_.resize(width_,height_);}
    if(bounds_changed||(!capture_only&&!visible_)){
        x_=origin.x;y_=origin.y;
        SetWindowPos(overlay_,HWND_TOPMOST,x_,y_,width_,height_,SWP_NOACTIVATE|(capture_only?0:SWP_SHOWWINDOW));
        if(!capture_only){visible_=true;last_probe_=0;}
    }
    if(!capture_only){
        ULONGLONG now=GetTickCount64();
        if(last_probe_==0||now-last_probe_>1500){
            last_probe_=now;
            const POINT probes[]{{x_+width_/2,y_+height_/2},{x_+width_-40,y_+40}};
            for(const auto& point:probes)if(WindowFromPoint(point)==overlay_){ShowWindow(overlay_,SW_HIDE);visible_=false;return false;}
        }
    }
    if(!renderer_.frame())return false;
    ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();ImGui::GetIO().DisplaySize=ImVec2(static_cast<float>(width_),static_cast<float>(height_));
    ImGui::NewFrame();view.draw_game_overlay(static_cast<float>(width_),static_cast<float>(height_));ImGui::Render();renderer_.present(capture,vsync);return true;
}
}
