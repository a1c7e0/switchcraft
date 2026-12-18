#include "launcher_session.hpp"
#include "switchcraft/minecraft_launch.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

using namespace sc;
using namespace sc::ui;

extern "C" int sc_minecraft_launch_prepare(const char *, const char *, const char *,
                                             ScMinecraftLaunchProgress, void *,
                                             char *error, size_t capacity) {
    if (error && capacity)
        std::snprintf(error, capacity, "snapshot target unavailable in this 1.20 fixture");
    return 0;
}

static void write(const std::string &p, const std::string &s) {
    std::filesystem::create_directories(std::filesystem::path(p).parent_path());
    std::ofstream f(p);
    f << s;
}

static void wait(LauncherSession &s) {
    for (int i = 0; i < 500 && s.view.transfer.active; i++) {
        s.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    s.poll();
    assert(!s.view.transfer.active);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    std::string base = argv[1], runtime = base + "/runtime", shared = base + "/shared";
    std::filesystem::create_directories(runtime + "/config");
    std::filesystem::create_directories(runtime + "/logs");
    std::filesystem::create_directories(shared + "/versions/1.20");
    write(shared + "/versions/1.20/1.20.json",
          R"({"id":"1.20","type":"release","mainClass":"x","libraries":[]})");
    save_json_atomic(runtime + "/config/launcher.json", Json{{"minecraft_root", shared},
                                                             {"heap_mib", 512},
                                                             {"unknown_setting", "preserved"},
                                                             {"network_ca_file", "test-ca"}});
    save_json_atomic(runtime + "/config/launcher-ui.json", Json{{"unknown_ui", 7}});

    std::vector<std::string> logs;
    std::string next_name = "World";
    LauncherServices svc;
    svc.sd_root = base;
    svc.lan_bind_ip = "127.0.0.1";
    svc.lan_port = 0;
    svc.system_dark = true;
    svc.system_zh = true;
    svc.keyboard = [&](const std::string &, const std::string &initial, unsigned) {
        return next_name.empty() ? initial : next_name;
    };
    svc.log = [&](const auto &s) { logs.push_back(s); };

    LauncherSession s(runtime, svc);
    s.initialize();
    assert(s.view.dark && s.view.lang == Lang::ZhCN && s.ca_bundle == "test-ca");

    // 1. Create instance & launch failure reporting on missing 1.20 snapshot target.
    s.view.selected_version = 1;
    s.input(Input::NewInstance);
    assert(s.view.page == Page::Create);
    s.input(Input::FocusRow, 0);
    s.input(Input::Confirm);
    s.input(Input::FocusRow, 3);
    s.input(Input::Confirm);
    assert(s.view.transfer.active);
    wait(s);
    assert(s.view.instances.size() == 1);
    auto id = s.view.instances[0].id;
    s.view.selected_instance = 0;
    s.view.page = Page::Details;
    s.view.cursor = 3;
    s.input(Input::Confirm);
    wait(s);
    assert(s.view.transfer.failed &&
           s.view.transfer.error == "snapshot target unavailable in this 1.20 fixture");
    assert(s.chain.empty());

    // 2. Edit + Cancel vs Edit + Save + Duplicate via Inspector / Details.
    s.view.page = Page::Instances;
    s.input(Input::Confirm); // focuses Inspector
    assert(s.view.focus == FocusZone::Inspector);
    s.input(Input::EditInstance);
    next_name = "discarded";
    s.input(Input::FocusRow, 0);
    s.input(Input::Confirm);
    s.input(Input::Back);
    assert(load_instance(runtime, id).name == "World");
    s.input(Input::EditInstance);
    next_name = "Renamed";
    s.input(Input::FocusRow, 0);
    s.input(Input::Confirm);
    s.input(Input::FocusRow, 3);
    s.input(Input::Confirm);
    wait(s);
    assert(load_instance(runtime, id).name == "Renamed");
    s.input(Input::Back); // leave Inspector -> Content
    s.input(Input::Duplicate);
    assert(s.view.instances.size() == 2);

    // 3. Archive cancel & confirm, then restore from Settings -> Archived (row 8).
    s.view.selected_instance = 0;
    s.view.page = Page::Details;
    s.input(Input::Archive);
    s.input(Input::Confirm); // default cursor 0 = Cancel
    assert(load_instance(runtime, id).id == id);
    s.input(Input::Archive);
    s.input(Input::Right);
    s.input(Input::Confirm);
    assert(!std::filesystem::exists(runtime + "/instances/" + id));
    s.view.page = Page::Settings;
    s.view.cursor = 8; // Archived Instances row in 0..9 Settings list
    s.input(Input::Confirm);
    assert(!s.view.archived_ids.empty());
    s.view.cursor = 0;
    s.input(Input::Confirm);
    assert(std::filesystem::exists(runtime + "/instances/" + id));

    // 4. Import Prism profile without modifying source.
    std::string source = base + "/external/prism";
    write(source + "/instance.cfg",
          "ConfigVersion=1.3\nInstanceType=OneSix\nname=Imported\nMaxMemAlloc=512\n");
    write(source + "/mmc-pack.json",
          R"({"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.20"}]})");
    std::filesystem::create_directories(source + "/.minecraft/saves/world");
    write(source + "/.minecraft/saves/world/level.dat", "safe");
    s.view.page = Page::Import;
    s.view.cursor = 0;
    s.view.import_path = source;
    s.input(Input::FocusRow, 1);
    s.input(Input::Confirm);
    wait(s);
    assert(!s.view.transfer.failed);
    assert(s.view.instances.size() >= 2);

    // 5. Plan export.
    s.view.plan = Json{{"ok", true}};
    s.view.page = Page::Plan;
    s.input(Input::Confirm);
    assert(std::filesystem::exists(runtime + "/logs/launch-plan.json"));

    // 6. Bilingual language toggle + Preferences persistence (Settings row 4 = Save).
    s.view.page = Page::Settings;
    s.view.focus = FocusZone::Content;
    s.view.cursor = 0;
    s.input(Input::Right); // ZhCN -> EnUS
    assert(s.view.lang == Lang::EnUS);
    s.view.cursor = 4; // Save Preferences
    s.input(Input::Confirm);
    auto cfg = read_json(runtime + "/config/launcher.json");
    assert(cfg["unknown_setting"] == "preserved" && cfg["network_ca_file"] == "test-ca");
    auto ui_cfg = read_json(runtime + "/config/launcher-ui.json");
    assert(ui_cfg["unknown_ui"] == 7 && ui_cfg["lang"] == "en-US");

    // Verify fresh session reloads saved English language cleanly.
    {
        LauncherSession s2(runtime, svc);
        s2.initialize();
        assert(s2.view.lang == Lang::EnUS);
    }

    // 7. Wi-Fi LAN server start/stop inside session.
    s.view.page = Page::Logs;
    s.input(Input::ToggleLanServer);
    assert(s.view.lan.running && s.view.lan.port > 0);
    s.input(Input::ToggleLanServer);
    assert(!s.view.lan.running);

    // 8. 13-step AutoTest trigger sets next-load chain cleanly.
    s.view.page = Page::TestCenter;
    s.input(Input::RunAllTests);
    assert(s.chain == "switch-diagnostics");
    assert(s.chain_args == "--autotest=native-platform");
    assert(std::filesystem::exists(runtime + "/logs/autotest-state.json"));
    s.chain.clear();
    s.chain_args.clear();

    // 9. Graceful Close while background task is active.
    s.view.page = Page::Import;
    s.view.import_path = source;
    s.view.cursor = 1;
    s.input(Input::Confirm);
    assert(s.view.transfer.active);
    s.input(Input::Close);
    assert(s.exit_when_idle);
    wait(s);
    assert(s.close_requested);
    s.finish();
    return 0;
}
