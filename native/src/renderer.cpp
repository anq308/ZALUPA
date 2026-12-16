#include "renderer.hpp"
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <wincodec.h>
#include <stdexcept>
#include <vector>
namespace dx {
Renderer::~Renderer(){if(latency_wait_){CloseHandle(latency_wait_);latency_wait_=nullptr;}}
bool Renderer::initialize(HWND window,Renderer* shared,bool transparent) {
    transparent_=transparent;
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = window;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    if(shared){
        device_=shared->device_;context_=shared->context_;
        Microsoft::WRL::ComPtr<IDXGIDevice> dxgi;Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;Microsoft::WRL::ComPtr<IDXGIFactory2> factory;
        if(FAILED(device_.As(&dxgi))||FAILED(dxgi->GetAdapter(&adapter))||FAILED(adapter->GetParent(IID_PPV_ARGS(&factory))))return false;
        RECT client{};GetClientRect(window,&client);DXGI_SWAP_CHAIN_DESC1 composition_desc{};
        composition_desc.Width=static_cast<UINT>(client.right);composition_desc.Height=static_cast<UINT>(client.bottom);
        composition_desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;composition_desc.SampleDesc.Count=1;composition_desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        composition_desc.BufferCount=2;composition_desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;composition_desc.Scaling=DXGI_SCALING_STRETCH;composition_desc.AlphaMode=DXGI_ALPHA_MODE_PREMULTIPLIED;
        composition_desc.Flags=DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        Microsoft::WRL::ComPtr<IDXGISwapChain1> chain;
        if(FAILED(factory->CreateSwapChainForComposition(device_.Get(),&composition_desc,nullptr,&chain))){
            composition_desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            composition_desc.Flags=0;
            if(FAILED(factory->CreateSwapChainForComposition(device_.Get(),&composition_desc,nullptr,&chain)))return false;
        }
        if(FAILED(chain.As(&swapchain_))||
            FAILED(DCompositionCreateDevice(dxgi.Get(),IID_PPV_ARGS(&composition_)))||FAILED(composition_->CreateTargetForHwnd(window,TRUE,&composition_target_))||
            FAILED(composition_->CreateVisual(&visual_))||FAILED(visual_->SetContent(swapchain_.Get()))||FAILED(composition_target_->SetRoot(visual_.Get()))||FAILED(composition_->Commit()))return false;
        Microsoft::WRL::ComPtr<IDXGISwapChain2> sc2;
        if(composition_desc.Flags&DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT&&SUCCEEDED(chain.As(&sc2))){
            sc2->SetMaximumFrameLatency(1);
            latency_wait_=sc2->GetFrameLatencyWaitableObject();
        }
        target();return target_!=nullptr;
    }
    D3D_FEATURE_LEVEL level;
    const D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    auto create = [&](D3D_DRIVER_TYPE driver) {
        return D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 2, D3D11_SDK_VERSION,
            &desc, swapchain_.ReleaseAndGetAddressOf(), device_.ReleaseAndGetAddressOf(), &level, context_.ReleaseAndGetAddressOf());
    };
    if (FAILED(create(D3D_DRIVER_TYPE_HARDWARE)) && FAILED(create(D3D_DRIVER_TYPE_WARP))) return false;
    target();
    return target_ != nullptr && ImGui_ImplDX11_Init(device_.Get(), context_.Get());
}
void Renderer::target() {
    Microsoft::WRL::ComPtr<ID3D11Texture2D> buffer;
    if (SUCCEEDED(swapchain_->GetBuffer(0, IID_PPV_ARGS(&buffer))))
        device_->CreateRenderTargetView(buffer.Get(), nullptr, target_.ReleaseAndGetAddressOf());
}
void Renderer::resize(unsigned width, unsigned height) {
    if (!swapchain_ || !width || !height) return;
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    target_.Reset();
    if (SUCCEEDED(swapchain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, latency_wait_ ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0))) target();
}
bool Renderer::frame() {
    if (!target_) return false;
    if (latency_wait_) WaitForSingleObjectEx(latency_wait_, 16, TRUE);
    return true;
}
bool Renderer::capture(const std::filesystem::path& file) {
    Microsoft::WRL::ComPtr<ID3D11Texture2D> source,staging;
    if(FAILED(swapchain_->GetBuffer(0,IID_PPV_ARGS(&source))))return false;
    D3D11_TEXTURE2D_DESC desc{};source->GetDesc(&desc);
    desc.BindFlags=0;desc.MiscFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(device_->CreateTexture2D(&desc,nullptr,&staging)))return false;
    context_->CopyResource(staging.Get(),source.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(FAILED(context_->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)))return false;
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    Microsoft::WRL::ComPtr<IWICStream> stream;
    Microsoft::WRL::ComPtr<IWICBitmapEncoder> encoder;
    Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
    bool success=false;
    if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))&&
        SUCCEEDED(factory->CreateStream(&stream))&&SUCCEEDED(stream->InitializeFromFilename(file.c_str(),GENERIC_WRITE))&&
        SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder))&&SUCCEEDED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache))&&
        SUCCEEDED(encoder->CreateNewFrame(&frame,nullptr))&&SUCCEEDED(frame->Initialize(nullptr))&&SUCCEEDED(frame->SetSize(desc.Width,desc.Height))) {
        WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
        std::vector<BYTE> pixels(desc.Width*desc.Height*4);
        for(UINT y=0;y<desc.Height;y++)for(UINT x=0;x<desc.Width;x++){
            auto* source_pixel=static_cast<BYTE*>(mapped.pData)+y*mapped.RowPitch+x*4;
            auto* target_pixel=pixels.data()+(y*desc.Width+x)*4;
            target_pixel[0]=source_pixel[2];target_pixel[1]=source_pixel[1];target_pixel[2]=source_pixel[0];target_pixel[3]=transparent_?source_pixel[3]:255;
        }
        success=SUCCEEDED(frame->SetPixelFormat(&format))&&IsEqualGUID(format,GUID_WICPixelFormat32bppBGRA)&&
            SUCCEEDED(frame->WritePixels(desc.Height,desc.Width*4,static_cast<UINT>(pixels.size()),pixels.data()))&&
            SUCCEEDED(frame->Commit())&&SUCCEEDED(encoder->Commit());
    }
    context_->Unmap(staging.Get(),0);return success;
}
void Renderer::present(const std::filesystem::path& capture_path, bool vsync) {
    const float color[]{transparent_?0.0f:0.035f,transparent_?0.0f:0.04f,transparent_?0.0f:0.055f,transparent_?0.0f:1.0f};
    auto* target = target_.Get();
    context_->OMSetRenderTargets(1, &target, nullptr);
    context_->ClearRenderTargetView(target, color);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    if(!capture_path.empty()&&!capture(capture_path))throw std::runtime_error("Cannot save render capture PNG");
    swapchain_->Present(vsync ? 1 : 0, 0);
}
}
