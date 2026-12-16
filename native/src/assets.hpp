#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <filesystem>
#include <map>
#include <queue>
#include <mutex>
#include <set>
#include <vector>
#include <condition_variable>
#include <thread>
#include <atomic>
namespace dx {
class Assets {
public:
    Assets(ID3D11Device* device, std::filesystem::path root);
    ~Assets();
    ID3D11ShaderResourceView* get(const std::string& kind, const std::string& name);
private:
    void work();
    bool download(const std::string& key, const std::filesystem::path& target);
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> decode(const std::filesystem::path& file);
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    std::filesystem::path root_;
    std::map<std::string, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> images_;
    std::set<std::string> requested_;
    std::set<std::string> ready_files_;
    std::queue<std::string> queue_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::atomic<bool> stop_{false};
    std::vector<std::thread> workers_;
};
}
