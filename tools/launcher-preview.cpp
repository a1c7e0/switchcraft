// Host rendering of the exact same bilingual anti-aliased UI code as the NRO.
#include "launcher_ui.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

namespace {
bool load_file(const char *path, std::vector<uint8_t> &out) {
    if (!path || !*path)
        return false;
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return !out.empty();
}
} // namespace

int main(int argc, char **argv) {
    if (argc < 3) {
        std::cerr << "Usage: launcher-preview LATIN.ttf OUTPUT.ppm [instances|details|settings|empty|versions|tests|logs|downloads|version|archive|import] [dark|light] [zh|en] [CJK_FONT.ttc]\n";
        return 2;
    }
    std::vector<uint8_t> primary_bytes, cjk_bytes;
    if (!load_file(argv[1], primary_bytes)) {
        std::cerr << "Cannot read preview font: " << argv[1] << "\n";
        return 1;
    }
    const char *cjk_path = argc > 6 ? argv[6] : "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc";
    load_file(cjk_path, cjk_bytes);

    std::vector<uint32_t> pixels(1280 * 720);
    sc::ui::Canvas c(1280, 720, 1280, pixels.data());
    if (!c.set_font(primary_bytes.data(), primary_bytes.size())) {
        std::cerr << "Cannot initialize primary font\n";
        return 1;
    }
    if (!cjk_bytes.empty())
        c.add_font(cjk_bytes.data(), cjk_bytes.size());

    sc::ui::LauncherView v;
    v.preview = true;
    v.shared_root = "sdmc:/minecraft/.minecraft";
    std::string page = argc > 3 ? argv[3] : "instances";
    std::string theme_arg = argc > 4 ? argv[4] : "dark";
    std::string lang_arg = argc > 5 ? argv[5] : "zh";
    v.dark = (theme_arg != "light");
    v.theme_mode = v.dark ? sc::ui::ThemeMode::Dark : sc::ui::ThemeMode::Light;
    v.lang = (lang_arg == "en") ? sc::ui::Lang::EnUS : sc::ui::Lang::ZhCN;

    v.instances = {
        {"vanilla", "Survival World", "26.4-snapshot-6", 512},
        {"creative", "Creative Redstone", "26.4-snapshot-6", 768},
        {"testing", "Vulkan Bench", "26.4-snapshot-6", 512},
        {"benchmark", "NVK Shaders", "26.4-snapshot-6", 640},
        {"archive_ready", "Snapshot Test", "26.4-snapshot-6", 512},
        {"coop", "Switch Co-op", "26.4-snapshot-6", 512},
        {"extra7", "Page 2 Profile #7", "26.4-snapshot-6", 512},
    };
    v.versions = {
        {"26.4-snapshot-6", "snapshot", true, true},
        {"26.4-snapshot-5", "snapshot", false, true},
        {"1.21.4", "release", false, false},
    };
    v.autotest = sc::autotest_load("/nonexistent-preview-dir");
    if (v.autotest.steps.size() >= 6) {
        v.autotest.steps[0].status = "pass";
        v.autotest.steps[0].elapsed_ms = 42;
        v.autotest.steps[0].detail = "mem=PASS fs=PASS thread=PASS";
        v.autotest.steps[1].status = "pass";
        v.autotest.steps[1].elapsed_ms = 18;
        v.autotest.steps[2].status = "pass";
        v.autotest.steps[2].elapsed_ms = 115;
        v.autotest.steps[3].status = "pass";
        v.autotest.steps[3].elapsed_ms = 24;
        v.autotest.steps[4].status = "pass";
        v.autotest.steps[4].elapsed_ms = 2010;
        v.autotest.steps[5].status = "pending";
        v.autotest.passed_count = 5;
        v.autotest.pending_count = 8;
    }
    v.lan.running = true;
    v.lan.ip = "192.168.1.42";
    v.lan.port = 8080;
    v.lan.url = "http://192.168.1.42:8080/";
    v.lan.requests_served = 4;
    v.transfer.title = "准备 26.4-snapshot-6 资源";
    v.transfer.active = false;
    v.log = {
        "[tick=1001] SESSION start app=minecraft-launcher source=preview",
        "[tick=1012] Applet type=3 (Application=3); full RAM available",
        "[tick=1080] Wi-Fi LAN server started at http://192.168.1.42:8080/",
        "[tick=1205] AutoTest queued 13 isolated steps via envSetNextLoad",
        "[tick=1310] [PASS] native-platform (42ms) mem=PASS fs=PASS thread=PASS",
    };

    if (page == "details")
        v.page = sc::ui::Page::Details;
    else if (page == "settings") {
        v.page = sc::ui::Page::Settings;
        v.sidebar_cursor = 4;
        v.cursor = 0;
    } else if (page == "empty") {
        v.instances.clear();
    } else if (page == "versions") {
        v.page = sc::ui::Page::Versions;
        v.sidebar_cursor = 1;
    } else if (page == "tests") {
        v.page = sc::ui::Page::TestCenter;
        v.sidebar_cursor = 2;
    } else if (page == "logs") {
        v.page = sc::ui::Page::Logs;
        v.sidebar_cursor = 3;
    } else if (page == "version") {
        v.page = sc::ui::Page::VersionDetails;
    } else if (page == "downloads") {
        v.page = sc::ui::Page::Transfers;
        v.transfer.active = true;
        v.transfer.bytes = 412000000;
        v.transfer.total = 599338934;
        v.transfer.message = "Verifying 5,459 SHA-1 assets from official manifest";
    } else if (page == "archive") {
        v.page = sc::ui::Page::ArchiveConfirm;
    } else if (page == "import") {
        v.page = sc::ui::Page::Import;
        v.import_path = "sdmc:/imports/My Prism Instance";
    }

    sc::ui::draw_launcher(c, v);
    std::ofstream out(argv[2], std::ios::binary);
    out << "P6\n1280 720\n255\n";
    for (auto p : pixels) {
        char rgb[] = {char(p & 255), char((p >> 8) & 255), char((p >> 16) & 255)};
        out.write(rgb, 3);
    }
    return out ? 0 : 1;
}
