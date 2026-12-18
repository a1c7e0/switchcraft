#include "launcher_ui.hpp"
#include <cassert>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static bool load_bytes(const char *path, std::vector<uint8_t> &out) {
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return !out.empty();
}

int main() {
    constexpr unsigned guard = 0x12345678u;
    std::vector<uint32_t> pixels(10 * 8 + 32, guard);
    sc::ui::Canvas canvas(8, 8, 10, pixels.data() + 16);
    canvas.clear({10, 20, 30, 255});
    canvas.push_clip({1, 1, 6, 6});
    canvas.fill_rect(-5, -5, 10, 10, {255, 0, 0, 128});
    canvas.rounded_rect(-2, -2, 12, 12, 4, {0, 180, 180, 200}, true);
    canvas.circle(7, 7, 5, {1, 2, 3, 255});
    canvas.line(-20, -20, 30, 30, {255, 255, 255, 255}, 2);
    canvas.outline_rect(-3, -3, 15, 15, {0, 255, 0, 255}, 2);
    canvas.shadow_rounded(0, 0, 8, 8, 3, 40);
    canvas.pop_clip();
    for (unsigned i = 0; i < 16; ++i) {
        assert(pixels[i] == guard);
        assert(pixels[pixels.size() - 1 - i] == guard);
    }
    for (unsigned y = 0; y < 8; ++y)
        assert(pixels[16 + y * 10 + 8] == guard && pixels[16 + y * 10 + 9] == guard);
    assert(!canvas.set_font(nullptr, 0));

    // Multi-font CJK + Latin measurement & rasterization sanity check when host fonts exist.
    std::vector<uint8_t> latin_font, cjk_font;
    if (load_bytes("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", latin_font)) {
        std::vector<uint32_t> ui_buf(320 * 120, 0xFF101010u);
        sc::ui::Canvas tc(320, 120, 320, ui_buf.data());
        assert(tc.set_font(latin_font.data(), latin_font.size()));
        if (load_bytes("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", cjk_font)) {
            assert(tc.add_font(cjk_font.data(), cjk_font.size()));
            int w_latin = tc.measure_text("Switchcraft", 22);
            int w_mix = tc.measure_text("Switchcraft 游戏实例", 22);
            assert(w_latin > 40 && w_mix > w_latin + 40);
            tc.text(10, 20, "游戏实例 Test", 24, {240, 244, 248, 255});
            bool drew_pixels = false;
            for (uint32_t px : ui_buf) {
                if (px != 0xFF101010u) {
                    drew_pixels = true;
                    break;
                }
            }
            assert(drew_pixels);
        }
    }

    // Unified hitbox geometry verification across workspace pages.
    sc::ui::LauncherView view;
    view.instances = {{"a", "A", "v", 512}, {"b", "B", "v", 512}, {"c", "C", "v", 512},
                      {"d", "D", "v", 512}, {"e", "E", "v", 512}, {"f", "F", "v", 512},
                      {"g", "G", "v", 512}, {"h", "H", "v", 512}};
    // Top row visible when cursor=0 -> card 0 & 1
    assert(sc::ui::launcher_hit(view, 300, 200) == 0);
    assert(sc::ui::launcher_hit(view, 600, 200) == 1);
    assert(sc::ui::launcher_hit(view, 530, 200) == -1); // gap between columns
    assert(sc::ui::launcher_hit(view, 280, 355) == -1); // gap between rows
    // Scrolled down to cursor=7 -> cards 4, 5, 6, 7 visible on page!
    view.cursor = 7;
    assert(sc::ui::launcher_hit(view, 300, 200) == 4);
    assert(sc::ui::launcher_hit(view, 600, 200) == 5);
    assert(sc::ui::launcher_hit(view, 300, 420) == 6);
    assert(sc::ui::launcher_hit(view, 600, 420) == 7);
    // Inspector action button 0 & 4 hitboxes
    auto h_insp0 = sc::ui::launcher_hit_box(view, 950, 320);
    assert(h_insp0.kind == sc::ui::HitKind::InspectorAction && h_insp0.index == 0);
    auto h_insp4 = sc::ui::launcher_hit_box(view, 950, 540);
    assert(h_insp4.kind == sc::ui::HitKind::InspectorAction && h_insp4.index == 4);

    // Sidebar tabs and footer actions
    assert(sc::ui::launcher_hit(view, 100, 125) == -10);
    assert(sc::ui::launcher_hit(view, 100, 200) == -11);
    assert(sc::ui::launcher_hit(view, 100, 275) == -12);
    assert(sc::ui::launcher_hit(view, 80, 686) == -20);
    assert(sc::ui::launcher_hit(view, 250, 686) == -21);
    assert(sc::ui::launcher_hit(view, 450, 686) == -22);
    assert(sc::ui::launcher_hit(view, 1180, 686) == -23);

    // Empty instances CTA button
    view.instances.clear();
    assert(sc::ui::launcher_hit(view, 540, 468) == -22);

    // TestCenter hitboxes
    view.page = sc::ui::Page::TestCenter;
    view.cursor = 0;
    view.autotest = sc::autotest_load("/nonexistent-hit-test");
    assert(sc::ui::launcher_hit_box(view, 900, 115).kind == sc::ui::HitKind::RunAllTests);
    assert(sc::ui::launcher_hit_box(view, 1060, 115).kind == sc::ui::HitKind::ResumeTests);
    assert(sc::ui::launcher_hit_box(view, 1180, 115).kind == sc::ui::HitKind::ResetTests);
    auto h_step = sc::ui::launcher_hit_box(view, 400, 270);
    assert(h_step.kind == sc::ui::HitKind::Row && h_step.index == 0);

    // Logs & Wi-Fi hitboxes
    view.page = sc::ui::Page::Logs;
    assert(sc::ui::launcher_hit_box(view, 1120, 140).kind == sc::ui::HitKind::ToggleLanServer);
    auto h_src2 = sc::ui::launcher_hit_box(view, 570, 255);
    assert(h_src2.kind == sc::ui::HitKind::LogSource && h_src2.index == 2);
    return 0;
}
