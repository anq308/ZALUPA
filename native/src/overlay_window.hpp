#pragma once
#include <windows.h>

namespace dx {
inline HWND create_overlay_window(HINSTANCE instance,const wchar_t* class_name,int x,int y,int width,int height){
    // Layered-window hit testing passes input across process/thread boundaries.
    auto window=CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP|WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        class_name,L"DOTKAXE game overlay",WS_POPUP,x,y,width,height,nullptr,nullptr,instance,nullptr);
    if(window&&!SetLayeredWindowAttributes(window,0,255,LWA_ALPHA)){DestroyWindow(window);return nullptr;}
    return window;
}
}
