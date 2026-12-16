#include "core.hpp"
#include "scripts.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

static void check(bool result, const char* message) { if (!result) throw std::runtime_error(message); }
int main() {
    try {
        dx::StateStore store;
        check(!store.snapshot().live(), "Uninitialized state must be offline");
        dx::GsiServer server(store);
        const auto token = dx::random_token();
        int port = 49170;
        while (port < 49200 && !server.start(port, token)) ++port;
        check(port < 49200, "No test listener port");
        httplib::Client client("127.0.0.1", port);
        client.set_connection_timeout(2);
        client.set_read_timeout(2);
        auto response = client.Get("/health");
        check(response && response->status == 200, "Health endpoint");
        response = client.Post("/gsi", "[]", "application/json");
        check(response && response->status == 400, "Array must be rejected");
        response = client.Post("/gsi", "{", "application/json");
        check(response && response->status == 400, "Malformed JSON must be rejected");
        dx::Json payload{{"provider",{{"appid",570}}},{"auth",{{"token","wrong"}}},
            {"hero",{{"name","npc_dota_hero_axe"},{"health",100},{"max_health",1000},{"level",8},{"alive",true}}},
            {"player",{{"gold",400},{"last_hits",30},{"denies",4}}},{"map",{{"clock_time",121}}}};
        response = client.Post("/gsi", payload.dump(), "application/json");
        check(response && response->status == 403, "Wrong token must be rejected");
        check(store.snapshot().sequence == 0, "Rejected packets must not update state");
        payload["auth"]["token"] = token;
        payload["provider"]["appid"] = 730;
        response = client.Post("/gsi", payload.dump(), "application/json");
        check(response && response->status == 422, "Wrong game must be rejected");
        payload["provider"]["appid"] = 570;
        response = client.Post("/gsi", payload.dump(), "application/json");
        check(response && response->status == 200, "Valid payload must be accepted");
        const auto snapshot = store.snapshot();
        response = client.Get("/health");
        check(response && dx::Json::parse(response->body).at("sequence") == 1, "Health reports accepted snapshot count");
        check(snapshot.live() && snapshot.sequence == 1, "Live snapshot");
        check(!snapshot.state.contains("auth"), "Auth must not reach Lua or UI");
        dx::StateStore second_store;
        dx::GsiServer second(second_store);
        check(!second.start(port, token), "Busy port must be reported");
        check(second.start(port + 100, token), "Listener must recover after failed bind");
        second.stop();
        check(second.start(port + 100, token), "Stopped listener must restart");
        second.stop();
        dx::Scripts scripts;
        scripts.reload(TEST_MODULE_DIR, dx::Json::object());
        check(scripts.modules.size() == 2, "Load bundled modules");
        scripts.update(snapshot);
        for (auto& module : scripts.modules) check(module->error.empty() && !module->rows.empty(), "Lua update produces metrics");
        dx::Snapshot stale = snapshot; stale.age = 11;
        check(!stale.live(), "Stale data must be offline");
        scripts.update(stale);
        check(scripts.modules[1]->rows.empty(), "Clock module must not present stale reminders");
        auto temporary = std::filesystem::temp_directory_path() / ("dotkaxe-test-" + token);
        std::filesystem::create_directories(temporary);
        struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove_all(path, ec); } } cleanup{temporary};
        { std::ofstream file(temporary / "loop.lua"); file << "return { update = function() while true do end end }"; }
        { std::ofstream file(temporary / "syntax.lua"); file << "return {{{"; }
        dx::Scripts bad;
        bad.reload(temporary, dx::Json::object());
        bad.update(snapshot);
        check(!bad.modules[0]->error.empty(), "Infinite Lua loop must stop");
        check(!bad.modules[1]->error.empty(), "Lua syntax error must remain visible");
        auto settings = dx::Settings::load(temporary / "settings.json");
        settings.modules["hero_status.lua"] = false;
        settings.port = port;
        settings.language = "zh";
        settings.show_empty = true;
        settings.save(temporary / "settings.json");
        settings.save(temporary / "settings.json");
        auto loaded = dx::Settings::load(temporary / "settings.json");
        check(loaded.token == settings.token && loaded.port == port, "Settings roundtrip and atomic replace");
        check(loaded.modules.at("hero_status.lua") == false, "Module enable state persists");
        check(loaded.language == "zh" && loaded.show_empty, "Language and inventory preferences persist");
        check(dx::gsi_config(loaded).find(loaded.token) != std::string::npos, "Config contains matching token");
        bool rejected = false;
        try { dx::install_gsi(temporary, loaded); } catch (...) { rejected = true; }
        check(rejected, "Invalid Dota directory must be rejected");
        check(dx::game_time(-5) == "-0:05" && dx::game_time(121) == "2:01", "Clock formatting");
        store.publish({{"provider",{{"appid",570}}}});
        check(!store.snapshot().state.contains("hero"), "Missing fields must expire on new snapshots");
        server.stop();
        check(!server.running(), "Clean listener shutdown");
        std::cout << "PASS: HTTP, auth, validation, snapshots, Lua, instruction budget, settings, config, shutdown\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n'; return 1;
    }
}
