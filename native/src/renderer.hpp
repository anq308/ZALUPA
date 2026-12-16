#pragma once
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <filesystem>
#include <dxgi1_3.h>
#include <dcomp.h>
namespace dx {
class Renderer {
public:
    ~Renderer();
    bool initialize(HWND window,Renderer* shared=nullptr,bool transparent=false);
    void resize(unsigned width, unsigned height);
    bool frame();
    void present(const std::filesystem::path& capture = {}, bool vsync = true);
    ID3D11Device* device() const { return device_.Get(); }
private:
    void target();
    bool capture(const std::filesystem::path& file);
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain> swapchain_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target_;
    bool transparent_=false;
    HANDLE latency_wait_=nullptr;
    Microsoft::WRL::ComPtr<IDCompositionDevice> composition_;
    Microsoft::WRL::ComPtr<IDCompositionTarget> composition_target_;
    Microsoft::WRL::ComPtr<IDCompositionVisual> visual_;
};
}
