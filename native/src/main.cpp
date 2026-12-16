#include "dashboard.hpp"
#include "renderer.hpp"
#include "ui.hpp"
#include "game_overlay.hpp"
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <fstream>
#include <memory>
#include <shellapi.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static dx::Dashboard* dashboard = nullptr;
static unsigned resize_width = 0, resize_height = 0;
static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, message, w, l)) return 1;
    switch (message) {
    case WM_NCCALCSIZE: if(w)return 0;break;
    case WM_GETMINMAXINFO:{auto* info=reinterpret_cast<MINMAXINFO*>(l);info->ptMinTrackSize={940,650};return 0;}
    case WM_NCHITTEST:{
        POINT point{static_cast<short>(LOWORD(l)),static_cast<short>(HIWORD(l))};ScreenToClient(hwnd,&point);
        RECT client{};GetClientRect(hwnd,&client);
        if(!IsZoomed(hwnd)){
            bool left=point.x<5,right=point.x>client.right-5,top=point.y<5,bottom=point.y>client.bottom-5;
            if(top&&left)return HTTOPLEFT;if(top&&right)return HTTOPRIGHT;if(bottom&&left)return HTBOTTOMLEFT;if(bottom&&right)return HTBOTTOMRIGHT;
            if(left)return HTLEFT;if(right)return HTRIGHT;if(top)return HTTOP;if(bottom)return HTBOTTOM;
        }
        if(point.y<54&&point.x>290&&point.x<client.right-465)return HTCAPTION;
        return HTCLIENT;
    }
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) { resize_width = LOWORD(l); resize_height = HIWORD(l); }
        return 0;
    case WM_HOTKEY:
        if (w == 1) {
            if (IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
            else { ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); }
        } else if (w == 2 && dashboard) dashboard->reload();
        else if(w==3&&dashboard)dashboard->toggle_farm();
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_SYSCOMMAND: if ((w & 0xfff0) == SC_KEYMENU) return 0; break;
    }
    return DefWindowProcW(hwnd, message, w, l);
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int) {
    std::filesystem::path root;
    try {
        const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        struct ComCleanup{HRESULT result;~ComCleanup(){if(SUCCEEDED(result))CoUninitialize();}}com_cleanup{com};
        wchar_t executable[32768]{};
        if (!GetModuleFileNameW(nullptr, executable, 32768)) throw std::runtime_error("Cannot locate executable");
        root = std::filesystem::path(executable).parent_path();
        auto settings = dx::Settings::load(root / "settings.json");
        settings.save(root / "settings.json");
        int argument_count = 0;
        auto arguments = CommandLineToArgvW(GetCommandLineW(), &argument_count);
        if (!arguments) throw std::runtime_error("Cannot parse command line");
        if (argument_count == 3 && std::wstring(arguments[1]) == L"--install-gsi") {
            const std::filesystem::path dota(arguments[2]);
            LocalFree(arguments);
            dx::install_gsi(dota, settings);
            return 0;
        }
        std::filesystem::path capture_path;
        std::filesystem::path overlay_capture;
        std::filesystem::path diagnostics_path;
        int initial_page=-1;
        int initial_tab=-1;
        int initial_subtab=0;
        int requested_width=0,requested_height=0;
        for(int i=1;i+1<argument_count;i++){
            if(std::wstring(arguments[i])==L"--capture")capture_path=arguments[++i];
            else if(std::wstring(arguments[i])==L"--capture-overlay")overlay_capture=arguments[++i];
            else if(std::wstring(arguments[i])==L"--diagnostics")diagnostics_path=arguments[++i];
            else if(std::wstring(arguments[i])==L"--ui-page")initial_page=_wtoi(arguments[++i]);
            else if(std::wstring(arguments[i])==L"--ui-tab")initial_tab=_wtoi(arguments[++i]);
            else if(std::wstring(arguments[i])==L"--ui-subtab")initial_subtab=_wtoi(arguments[++i]);
            else if(std::wstring(arguments[i])==L"--ui-size")swscanf_s(arguments[++i],L"%dx%d",&requested_width,&requested_height);
            else if(std::wstring(arguments[i])==L"--ui-language"){
                std::wstring language=arguments[++i];
                if(language==L"ru")settings.language="ru";else if(language==L"en")settings.language="en";else if(language==L"zh")settings.language="zh";
            }
        }
        LocalFree(arguments);
        dx::StateStore store;
        dx::GsiServer server(store);
        server.start(settings.port, settings.token);
        const bool smoke = std::wstring(command).find(L"--smoke-test") != std::wstring::npos;
        ImGui_ImplWin32_EnableDpiAwareness();
        WNDCLASSEXW wc{sizeof(wc), CS_CLASSDC, window_proc, 0, 0, instance, nullptr, LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr, L"DOTKAXE.Native", nullptr};
        wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));wc.hIconSm=wc.hIcon;
        if (!RegisterClassExW(&wc)) throw std::runtime_error("Cannot register window class");
        const int width=std::min(requested_width>=940?requested_width:1180,GetSystemMetrics(SM_CXSCREEN)-40),height=std::min(requested_height>=650?requested_height:820,GetSystemMetrics(SM_CYSCREEN)-60);
        auto window = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"DOTKAXE", WS_POPUP|WS_THICKFRAME|WS_MINIMIZEBOX|WS_MAXIMIZEBOX,
            (GetSystemMetrics(SM_CXSCREEN)-width)/2,(GetSystemMetrics(SM_CYSCREEN)-height)/2,width,height,nullptr,nullptr,instance,nullptr);
        if (!window) throw std::runtime_error("Cannot create window");
        IMGUI_CHECKVERSION(); ImGui::CreateContext();
        auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        dx::ui::setup(root);
        dx::Renderer graphics;
        if (!graphics.initialize(window)) throw std::runtime_error("Cannot initialize Direct3D 11");
        if (!ImGui_ImplWin32_Init(window)) throw std::runtime_error("Cannot initialize Win32 backend");
        if(smoke){settings.game["farm"]=false;settings.game["combo"]=false;}
        dx::Dashboard view(root,settings,store,server,window,graphics.device());dashboard=&view;if(initial_page>=0)view.open_page(initial_page);if(initial_tab>=0)view.open_feature_tab(initial_tab,initial_subtab);
        dx::GameOverlay overlay(graphics);
        const bool hotkey8 = RegisterHotKey(window, 1, MOD_NOREPEAT, VK_F8) != FALSE;
        const bool hotkey9 = RegisterHotKey(window, 2, MOD_NOREPEAT, VK_F9) != FALSE;
        const auto farm_key_name = dx::game::hotkey_name(view.runtime().config().farm_key);
        const bool hotkey6 = RegisterHotKey(window, 3, MOD_NOREPEAT, view.runtime().config().farm_key) != FALSE;
        view.set_farm_hotkey_ok(hotkey6);
        if (!hotkey8 || !hotkey9 || !hotkey6) {
            std::wstring title = L"DOTKAXE - hotkey conflict (";
            title.append(farm_key_name.begin(), farm_key_name.end());
            title += L" / F8 / F9)";
            SetWindowTextW(window, title.c_str());
        }
        if (settings.topmost) SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        const bool background=std::wstring(command).find(L"--start-hidden")!=std::wstring::npos;
        ShowWindow(window, smoke||background ? SW_HIDE : SW_SHOWDEFAULT);
        const auto started = dx::Clock::now();
        auto last_diagnostic=started-std::chrono::seconds(2);
        bool quit = false;
        while (!quit) {
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message); DispatchMessageW(&message);
                if (message.message == WM_QUIT) quit = true;
            }
            if (quit) break;
            if(!diagnostics_path.empty()&&dx::Clock::now()-last_diagnostic>std::chrono::seconds(1)){
                auto world=view.runtime().snapshot();auto status=view.runtime().status();auto cfg=view.runtime().config();
                dx::Json diagnostic{{"ready",world.ready},{"error",world.error},{"identities",world.identities},{"local_index",world.local_index},{"matrix",world.matrix_valid},
                    {"farm_enabled",cfg.farm},{"farm_state",static_cast<int>(status.farm_state)},{"farm_hotkey",view.farm_hotkey_ok()},{"bindings",status.key_bindings_loaded},{"commands",status.commands},
                    {"outgoing_orders",world.outgoing_orders},{"server_orders",world.server_orders},{"nearby",status.nearby_creeps},{"onscreen",status.onscreen_creeps},
                    {"target",status.observed_target},{"health",status.observed_health},{"predicted_health",status.predicted_health},{"damage",status.hit_damage},{"one_hit_threshold",status.one_hit_threshold},{"impact_ms",status.impact_ms},{"last_action",status.last_action}};
                for(const auto& unit:world.units)if(unit.index==world.local_index)diagnostic["local"]={{"name",unit.name},{"alive",unit.alive},{"dormant",unit.dormant},{"health",unit.health},{"damage",unit.damage_min},{"range",unit.attack_range},{"attack_point",unit.attack_point},{"attack_period",unit.attack_period},{"last_attack",unit.last_attack},{"simulation_time",unit.simulation_time},{"attack_elapsed",unit.attack_elapsed},{"attack_clock_known",unit.attack_clock_known},{"projectile_speed",unit.projectile_speed}};
                std::ofstream output(diagnostics_path);if(output)output<<diagnostic.dump(2);
                last_diagnostic=dx::Clock::now();
            }
            if (resize_width && resize_height) { graphics.resize(resize_width, resize_height); resize_width = resize_height = 0; }
            if (smoke && dx::Clock::now() - started > std::chrono::seconds(2)) break;
            if (!smoke && (!IsWindowVisible(window) || IsIconic(window))) { if(!overlay.render(view,false,{},true))Sleep(10);continue; }
            if (!graphics.frame()) { Sleep(50); continue; }
            ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
            view.draw();ImGui::Render();
            bool save_capture=!capture_path.empty()&&dx::Clock::now()-started>std::chrono::milliseconds(1400);
            graphics.present(save_capture?capture_path:std::filesystem::path{},true);
            if(save_capture)capture_path.clear();
            if(!overlay_capture.empty()&&dx::Clock::now()-started>std::chrono::milliseconds(1500)){
                if(overlay.render(view,true,overlay_capture,false))overlay_capture.clear();
            }else if(!smoke)overlay.render(view,false,{},false);
        }
        dashboard = nullptr;
        UnregisterHotKey(window, 1); UnregisterHotKey(window, 2); UnregisterHotKey(window, 3);
        ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
        if (IsWindow(window)) DestroyWindow(window);
        UnregisterClassW(wc.lpszClassName, instance);
        return 0;
    } catch (const std::exception& e) {
        if (!root.empty()) { std::ofstream log(root / "error.log", std::ios::app); log << e.what() << '\n'; }
        MessageBoxA(nullptr, e.what(), "DOTKAXE startup error", MB_OK | MB_ICONERROR);
        return 1;
    }
}
