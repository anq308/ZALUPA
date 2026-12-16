#include "assets.hpp"
#include <windows.h>
#include <winhttp.h>
#include <wincodec.h>
#include <fstream>
#include <vector>
#include <algorithm>

namespace dx {
using Microsoft::WRL::ComPtr;
struct InternetHandle {
    HINTERNET value = nullptr;
    explicit InternetHandle(HINTERNET handle) : value(handle) {}
    ~InternetHandle() { if (value) WinHttpCloseHandle(value); }
    operator HINTERNET() const { return value; }
};
Assets::Assets(ID3D11Device* device, std::filesystem::path root) : device_(device), root_(std::move(root)) {
    for (int i = 0; i < 4; ++i) workers_.emplace_back([this] { work(); });
}
Assets::~Assets() {
    stop_ = true;
    cv_.notify_all();
    for (auto& worker : workers_) if (worker.joinable()) worker.join();
}
ID3D11ShaderResourceView* Assets::get(const std::string& kind, const std::string& name) {
    if ((kind != "heroes" && kind != "hero_icons" && kind != "abilities" && kind != "items" && kind != "maps") || name.empty() || name.size() > 100 ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos) return nullptr;
    auto key = kind+"/"+name;
    if (auto it = images_.find(key); it != images_.end()) return it->second.Get();
    bool pending = false;
    bool newly_ready = false;
    {
        std::lock_guard lock(mutex_);
        if (ready_files_.erase(key) > 0) newly_ready = true;
        else pending = requested_.contains(key);
    }
    if (!pending || newly_ready) {
        auto bundled = root_ / "assets/icons" / (key+".png");
        auto cached = root_ / "cache/icons" / (key+".png");
        auto path = std::filesystem::exists(bundled) ? bundled : cached;
        if (std::filesystem::exists(path)) {
            auto texture = decode(path);
            if (texture) { auto* ptr = texture.Get(); images_.emplace(key,std::move(texture)); return ptr; }
            images_.emplace(key,nullptr); return nullptr;
        }
    }
    if (kind == "maps" || pending) return nullptr;
    {
        std::lock_guard lock(mutex_);
        if (requested_.insert(key).second) { queue_.push(key); cv_.notify_one(); }
    }
    return nullptr;
}
void Assets::work() {
    while (!stop_) {
        std::string key;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock,[this]{ return stop_ || !queue_.empty(); });
            if (stop_) break;
            key = std::move(queue_.front()); queue_.pop();
        }
        try {
            if (download(key, root_ / "cache/icons" / (key + ".png"))) {
                std::lock_guard lock(mutex_);
                ready_files_.insert(key);
            }
        } catch (...) { /* Artwork is optional offline. */ }
    }
}
bool Assets::download(const std::string& key, const std::filesystem::path& target) {
    InternetHandle session(WinHttpOpen(L"DOTKAXE/0.4",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if (!session.value) return false;
    WinHttpSetTimeouts(session,2500,2500,2500,3500);
    InternetHandle connection(WinHttpConnect(session,L"cdn.cloudflare.steamstatic.com",INTERNET_DEFAULT_HTTPS_PORT,0));
    if (!connection.value) return false;
    std::string uri_key = key;
    if (uri_key.starts_with("hero_icons/")) uri_key = "heroes/icons/" + uri_key.substr(11);
    auto uri = std::string("/apps/dota2/images/dota_react/")+uri_key+".png";
    std::wstring wide(uri.begin(),uri.end());
    InternetHandle request(WinHttpOpenRequest(connection,L"GET",wide.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    if (!request.value || !WinHttpSendRequest(request,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0) || !WinHttpReceiveResponse(request,nullptr)) return false;
    DWORD status = 0, length = sizeof status;
    if (!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&length,WINHTTP_NO_HEADER_INDEX) || status != 200) return false;
    std::vector<unsigned char> bytes;
    while (!stop_) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request,&available)) return false;
        if (!available) break;
        if (bytes.size()+available > 2*1024*1024) return false;
        auto offset = bytes.size(); bytes.resize(offset+available);
        DWORD read = 0;
        if (!WinHttpReadData(request,bytes.data()+offset,available,&read)) return false;
        bytes.resize(offset+read);
    }
    if (stop_ || bytes.size() < 8 || bytes[0] != 137 || bytes[1] != 'P' || bytes[2] != 'N' || bytes[3] != 'G') return false;
    std::filesystem::create_directories(target.parent_path());
    auto temporary = target; temporary += L".tmp";
    { std::ofstream file(temporary,std::ios::binary); file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size()); if (!file) return false; }
    return MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING) != FALSE;
}
ComPtr<ID3D11ShaderResourceView> Assets::decode(const std::filesystem::path& file) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(file.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder)) ||
        FAILED(decoder->GetFrame(0,&frame)) || FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) return {};
    UINT width=0,height=0;
    if (FAILED(converter->GetSize(&width,&height)) || !width || !height || width > 2048 || height > 2048) return {};
    std::vector<unsigned char> pixels(width*height*4);
    if (FAILED(converter->CopyPixels(nullptr,width*4,static_cast<UINT>(pixels.size()),pixels.data()))) return {};
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=width; desc.Height=height; desc.MipLevels=1; desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count=1;
    desc.Usage=D3D11_USAGE_IMMUTABLE; desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{pixels.data(),width*4,0};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device_->CreateTexture2D(&desc,&data,&texture)) || FAILED(device_->CreateShaderResourceView(texture.Get(),nullptr,&view))) return {};
    return view;
}
}
