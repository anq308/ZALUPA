#include "overlay_window.hpp"
#include <iostream>
#include <dwmapi.h>

LRESULT CALLBACK test_proc(HWND window,UINT message,WPARAM w,LPARAM l){
    if(message==WM_NCHITTEST)return HTCLIENT;
    return DefWindowProcW(window,message,w,l);
}
int main(){
    auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW cls{};cls.hInstance=instance;cls.lpfnWndProc=test_proc;cls.lpszClassName=L"DOTKAXE.Test.Input";
    if(!RegisterClassW(&cls))return 1;
    auto base=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,cls.lpszClassName,L"",WS_POPUP,8,8,24,24,nullptr,nullptr,instance,nullptr);
    if(!base)return 2;
    SetWindowPos(base,HWND_TOPMOST,8,8,24,24,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    DwmFlush();
    RECT area{};GetWindowRect(base,&area);POINT point{(area.left+area.right)/2,(area.top+area.bottom)/2};
    const auto wait_hit=[&](HWND expected){
        for(int i=0;i<50;i++){
            MSG message;while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
            DwmFlush();if(WindowFromPoint(point)==expected)return true;Sleep(10);
        }return false;
    };
    bool control=wait_hit(base);
    auto overlay=dx::create_overlay_window(instance,cls.lpszClassName,area.left,area.top,area.right-area.left,area.bottom-area.top);
    if(!overlay){DestroyWindow(base);return 3;}
    SetWindowLongPtrW(overlay,GWLP_HWNDPARENT,reinterpret_cast<LONG_PTR>(base));
    SetWindowPos(overlay,HWND_TOPMOST,area.left,area.top,area.right-area.left,area.bottom-area.top,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    DwmFlush();
    // The test procedure always returns HTCLIENT. Passing through must come from
    // layered-window hit testing, not the production HTTRANSPARENT fallback.
    bool passed=wait_hit(base);
    auto style=GetWindowLongPtrW(overlay,GWL_EXSTYLE);
    bool layered=(style&WS_EX_LAYERED)&&(style&WS_EX_TRANSPARENT);
    DestroyWindow(overlay);DestroyWindow(base);
    std::cout<<"Control receives input: "<<control<<"; layered flags: "<<layered<<"; overlay passes input: "<<passed<<'\n';
    return control&&layered&&passed?0:4;
}
