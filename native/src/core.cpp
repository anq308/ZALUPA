#include "core.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <algorithm>

namespace dx {
void StateStore::publish(Json data) {
    // Each GSI POST contains a current snapshot. Missing fields must expire.
    data.erase("auth");
    data.erase("previously");
    data.erase("added");
    std::lock_guard lock(mutex_);
    state_ = std::move(data);
    ++sequence_;
    received_ = Clock::now();
}
Snapshot StateStore::snapshot() const {
    std::lock_guard lock(mutex_);
    return {state_, sequence_, sequence_ ? std::chrono::duration<double>(Clock::now() - received_).count() : -1};
}
GsiServer::GsiServer(StateStore& store) : store_(store) {
    server_.set_socket_options([](socket_t socket) {
        const int exclusive = 1;
        setsockopt(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof exclusive);
    });
    server_.new_task_queue = [] { return new httplib::ThreadPool(2); };
    server_.set_payload_max_length(1024 * 1024);
    server_.set_read_timeout(2, 0);
    server_.set_write_timeout(2, 0);
    server_.Get("/health", [this](const auto&, auto& res) {
        auto snapshot = store_.snapshot();
        res.set_content(Json{{"status","ok"},{"sequence",snapshot.sequence},{"age",snapshot.age},{"live",snapshot.live()}}.dump(), "application/json");
    });
    server_.Post("/gsi", [this](const auto& req, auto& res) {
        auto data = Json::parse(req.body, nullptr, false);
        if (!data.is_object()) { res.status = 400; return; }
        auto auth = object(data, "auth");
        if (text(auth, "token", "") != token_) { res.status = 403; return; }
        if (!object(data, "provider").contains("appid") || number(object(data, "provider"), "appid") != 570) {
            res.status = 422; return;
        }
        store_.publish(std::move(data));
        res.set_content("{}", "application/json");
    });
}
GsiServer::~GsiServer() { stop(); }
bool GsiServer::start(int port, const std::string& token) {
    if (worker_.joinable() || port < 1024 || port > 65535 || token.empty()) return false;
    token_ = token;
    server_.stop(); // Reset cpp-httplib's failed-bind state before retrying.
    if (!server_.bind_to_port("127.0.0.1", port)) return false;
    worker_ = std::thread([this] { server_.listen_after_bind(); });
    server_.wait_until_ready();
    return server_.is_running();
}
void GsiServer::stop() {
    server_.stop();
    if (worker_.joinable()) worker_.join();
}
std::string random_token() {
    unsigned char bytes[24];
    if (BCryptGenRandom(nullptr, bytes, sizeof(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
        throw std::runtime_error("Cannot generate GSI token");
    std::ostringstream out;
    for (auto b : bytes) out << std::hex << std::setw(2) << std::setfill('0') << int(b);
    return out.str();
}
Settings Settings::load(const std::filesystem::path& file) {
    Settings result;
    if (std::filesystem::exists(file)) {
        std::ifstream input(file);
        auto j = Json::parse(input, nullptr, false);
        if (!j.is_object()) throw std::runtime_error("Invalid settings.json. Restore valid JSON or rename the file.");
        result.port = static_cast<int>(number(j, "port", 43071));
        if (result.port < 1024 || result.port > 65535) throw std::runtime_error("GSI port must be 1024..65535");
        if (j.contains("topmost") && j["topmost"].is_boolean()) result.topmost = j["topmost"].get<bool>();
        result.scale = static_cast<float>(std::clamp(number(j, "scale", 1), 0.85, 1.25));
        result.token = text(j, "token", "");
        result.modules = object(j, "modules");
        result.game = object(j, "game");
        result.language = text(j, "language", "ru");
        if (result.language != "ru" && result.language != "en" && result.language != "zh") result.language = "ru";
        if (j.contains("show_empty") && j["show_empty"].is_boolean()) result.show_empty = j["show_empty"].get<bool>();
    }
    if (result.token.empty()) result.token = random_token();
    if (result.token.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos || result.token.size() < 32)
        throw std::runtime_error("Invalid token in settings.json");
    return result;
}
void Settings::save(const std::filesystem::path& file) const {
    auto temporary = file;
    temporary += L".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output << Json{{"port",port},{"topmost",topmost},{"scale",scale},{"language",language},{"show_empty",show_empty},{"token",token},{"modules",modules},{"game",game}}.dump(2);
        output.flush();
        if (!output) throw std::runtime_error("Cannot write settings.json");
    }
    if (!MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Cannot replace settings.json");
}
std::string gsi_config(const Settings& s) {
    std::ostringstream out;
    out << "\"DOTKAXE\"\n{\n\t\"uri\" \"http://127.0.0.1:" << s.port << "/gsi\"\n"
        << "\t\"timeout\" \"5.0\"\n\t\"buffer\" \"0.1\"\n\t\"throttle\" \"0.2\"\n\t\"heartbeat\" \"5.0\"\n"
        << "\t\"auth\" { \"token\" \"" << s.token << "\" }\n\t\"data\"\n\t{\n";
    for (auto key : {"provider","map","player","hero","abilities","items"}) out << "\t\t\"" << key << "\" \"1\"\n";
    out << "\t}\n}\n";
    return out.str();
}
void install_gsi(const std::filesystem::path& dota, const Settings& settings) {
    if (!std::filesystem::is_regular_file(dota / "game/bin/win64/dota2.exe"))
        throw std::runtime_error("Select the dota 2 beta directory containing game/bin/win64/dota2.exe");
    auto folder = dota / "game/dota/cfg/gamestate_integration";
    std::filesystem::create_directories(folder);
    auto target = folder / "gamestate_integration_dotkaxe.cfg";
    if (std::filesystem::exists(target))
        std::filesystem::copy_file(target, target.wstring() + L".bak", std::filesystem::copy_options::overwrite_existing);
    std::ofstream output(target, std::ios::binary | std::ios::trunc);
    output << gsi_config(settings);
    output.flush();
    if (!output) throw std::runtime_error("Cannot write GSI configuration");
}
std::string text(const Json& value, const char* key, const std::string& fallback) {
    if (!value.is_object() || !value.contains(key)) return fallback;
    const auto& v = value.at(key);
    if (v.is_string()) return v.get<std::string>();
    if (v.is_number() || v.is_boolean()) return v.dump();
    return fallback;
}
double number(const Json& value, const char* key, double fallback) {
    if (!value.is_object() || !value.contains(key) || !value.at(key).is_number()) return fallback;
    return value.at(key).get<double>();
}
Json object(const Json& parent, const char* key) {
    if (parent.is_object() && parent.contains(key) && parent.at(key).is_object()) return parent.at(key);
    return Json::object();
}
std::string game_time(int seconds) {
    auto absolute = std::abs(static_cast<int64_t>(seconds));
    std::ostringstream out;
    if (seconds < 0) out << '-';
    out << absolute / 60 << ':' << std::setw(2) << std::setfill('0') << absolute % 60;
    return out.str();
}
}
