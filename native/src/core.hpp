#pragma once
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

namespace dx {
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
struct Snapshot {
    Json state = Json::object();
    uint64_t sequence = 0;
    double age = -1;
    bool live() const { return age >= 0 && age < 10; }
};
class StateStore {
public:
    void publish(Json data);
    Snapshot snapshot() const;
private:
    mutable std::mutex mutex_;
    Json state_ = Json::object();
    uint64_t sequence_ = 0;
    Clock::time_point received_{};
};
class GsiServer {
public:
    explicit GsiServer(StateStore& store);
    ~GsiServer();
    bool start(int port, const std::string& token);
    void stop();
    bool running() const { return server_.is_running(); }
private:
    StateStore& store_;
    httplib::Server server_;
    std::thread worker_;
    std::string token_;
};
struct Settings {
    int port = 43071;
    bool topmost = true;
    float scale = 1.0f;
    std::string language = "ru";
    bool show_empty = false;
    std::string token;
    Json modules = Json::object();
    Json game = Json::object();
    static Settings load(const std::filesystem::path& file);
    void save(const std::filesystem::path& file) const;
};
std::string random_token();
std::string gsi_config(const Settings& settings);
void install_gsi(const std::filesystem::path& dota, const Settings& settings);
std::string text(const Json& object, const char* key, const std::string& fallback = "--");
double number(const Json& object, const char* key, double fallback = 0);
Json object(const Json& parent, const char* key);
std::string game_time(int seconds);
}
