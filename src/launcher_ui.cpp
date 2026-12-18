#include "launcher_ui.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace sc::ui {
namespace {

struct Palette {
    Color bg;
    Color panel;
    Color card;
    Color card_alt;
    Color elevated;
    Color ink;
    Color muted;
    Color line;
    Color accent;
    Color accent_dark;
    Color selected;
    Color ok_bg;
    Color ok_fg;
    Color warn_bg;
    Color warn_fg;
    Color err_bg;
    Color err_fg;
    Color on_accent;
};

Palette palette(bool dark) {
    if (dark) {
        return {
            {17, 20, 26, 255},    // bg
            {23, 27, 35, 255},    // panel
            {30, 35, 45, 255},    // card
            {26, 30, 39, 255},    // card_alt
            {38, 45, 58, 255},    // elevated
            {242, 246, 250, 255}, // ink
            {148, 160, 178, 255}, // muted
            {52, 60, 76, 255},    // line
            {44, 212, 198, 255},  // accent
            {25, 168, 158, 255},  // accent_dark
            {28, 62, 69, 255},    // selected
            {19, 68, 52, 255},    // ok_bg
            {82, 229, 152, 255},  // ok_fg
            {78, 54, 18, 255},    // warn_bg
            {251, 191, 36, 255},  // warn_fg
            {80, 30, 36, 255},    // err_bg
            {248, 113, 113, 255}, // err_fg
            {11, 23, 26, 255},    // on_accent
        };
    }
    return {
        {238, 242, 247, 255}, // bg
        {250, 252, 255, 255}, // panel
        {255, 255, 255, 255}, // card
        {244, 247, 251, 255}, // card_alt
        {232, 238, 246, 255}, // elevated
        {24, 30, 38, 255},    // ink
        {98, 109, 125, 255},  // muted
        {209, 216, 226, 255}, // line
        {0, 156, 148, 255},   // accent
        {0, 128, 120, 255},   // accent_dark
        {214, 243, 240, 255}, // selected
        {214, 247, 231, 255}, // ok_bg
        {12, 122, 69, 255},   // ok_fg
        {254, 243, 199, 255}, // warn_bg
        {168, 92, 6, 255},    // warn_fg
        {254, 226, 226, 255}, // err_bg
        {185, 28, 28, 255},   // err_fg
        {255, 255, 255, 255}, // on_accent
    };
}

constexpr int kSidebarX = 20;
constexpr int kSidebarY = 88;
constexpr int kSidebarW = 208;
constexpr int kSidebarH = 550;

constexpr int kMainX = 244;
constexpr int kMainY = 88;
constexpr int kMainW = 1016;
constexpr int kMainH = 550;

constexpr int kGridX = 244;
constexpr int kGridY = 140;
constexpr int kGridW = 590;
constexpr int kGridH = 444;
constexpr int kCardW = 278;
constexpr int kCardH = 210;
constexpr int kCardGapX = 16;
constexpr int kCardGapY = 14;

constexpr int kInspectorX = 852;
constexpr int kInspectorY = 88;
constexpr int kInspectorW = 408;
constexpr int kInspectorH = 502;

bool is_home_tab(Page p) {
    return p == Page::Instances || p == Page::Versions || p == Page::TestCenter ||
           p == Page::Logs || p == Page::Settings;
}

std::string byte_label(uint64_t bytes) {
    if (bytes < 1024)
        return std::to_string(bytes) + " B";
    if (bytes < 1048576)
        return std::to_string(bytes / 1024) + " KiB";
    return std::to_string(bytes / 1048576) + " MiB";
}

void draw_block_icon(Canvas &c, int x, int y, int size, Color accent) {
    c.rounded_rect(x, y, size, size, std::max(6, size / 5), accent, true);
    int u = std::max(4, size / 5);
    c.rounded_rect(x + u / 2, y + u / 2, size - u, u + 2, 3, {255, 255, 255, 130}, true);
    c.fill_rect(x + u, y + u * 2, u, u, {255, 255, 255, 225});
    c.fill_rect(x + u * 3, y + u * 2, u, u, {255, 255, 255, 225});
    c.fill_rect(x + u * 2, y + u * 3, u, u, {255, 255, 255, 195});
}

void draw_pill(Canvas &c, Rect r, std::string_view label, float font_size, Color bg, Color fg) {
    c.rounded_rect(r, r.h / 2, bg, true);
    c.text_centered(r, label, font_size, fg, true);
}

void draw_key_hint(Canvas &c, int x, int y, const std::string &key, const std::string &label,
                   const Palette &pal, std::vector<HitBox> &hits, HitKind kind, int max_w = 240) {
    int kw = key.size() > 2 ? 44 : 28;
    Rect box{x, y, std::min(max_w, kw + 10 + c.measure_text(label, 19) + 12), 34};
    if (key.size() > 2)
        c.rounded_rect(x, y + 3, kw, 28, 8, pal.elevated, true);
    else
        c.circle(x + kw / 2, y + 17, 14, pal.ink, true);
    c.text_centered({x, y + 3, kw, 28}, key, key.size() > 2 ? 15.0f : 16.0f,
                    key.size() > 2 ? pal.ink : pal.bg, false);
    c.text(x + kw + 10, y + 7, label, 19, pal.ink, box.w - kw - 12, true);
    hits.push_back({kind, 0, box});
}

std::vector<unsigned> filtered_version_indices(const LauncherView &v) {
    std::vector<unsigned> out;
    for (unsigned i = 0; i < v.versions.size(); ++i) {
        const auto &row = v.versions[i];
        if (v.version_filter == 1 && row.type != "snapshot" && row.id != "26.4-snapshot-6")
            continue;
        if (v.version_filter == 2 && row.type != "release")
            continue;
        out.push_back(i);
    }
    return out;
}

unsigned instances_start_row(const LauncherView &v) {
    if (v.instances.empty())
        return 0;
    unsigned total_rows = (unsigned(v.instances.size()) + 1u) / 2u;
    unsigned cur_row = std::min<unsigned>(v.cursor, unsigned(v.instances.size() - 1)) / 2u;
    if (total_rows <= 2)
        return 0;
    return std::clamp<int>(int(cur_row) - 1, 0, int(total_rows) - 2);
}

Rect instance_card_rect(unsigned visible_slot) {
    int col = int(visible_slot % 2);
    int row = int(visible_slot / 2);
    return {kGridX + col * (kCardW + kCardGapX), kGridY + row * (kCardH + kCardGapY), kCardW, kCardH};
}

Rect inspector_button_rect(unsigned idx) {
    return {kInspectorX + 20, kInspectorY + 216 + int(idx) * 54, kInspectorW - 40, 44};
}

std::vector<std::string> plan_lines(const LauncherView &v) {
    std::vector<std::string> lines;
    if (!v.plan.is_object())
        return lines;
    auto push_array = [&](const char *heading, const char *key) {
        if (v.plan.contains(key) && v.plan[key].is_array() && !v.plan[key].empty()) {
            lines.push_back(std::string("[") + heading + "]");
            for (const auto &el : v.plan[key]) {
                if (el.is_string())
                    lines.push_back("  - " + el.get<std::string>());
                else
                    lines.push_back("  - " + el.dump());
            }
        }
    };
    push_array(tr(v.lang, "阻塞项", "Blockers"), "blockers");
    push_array(tr(v.lang, "缺失文件", "Missing Files"), "missing_files");
    push_array(tr(v.lang, "警告", "Warnings"), "warnings");
    if (lines.empty())
        lines.push_back(tr(v.lang, "所有关键检查已就绪，可尝试启动 Demo。",
                           "All key prerequisites verified. Ready to launch Demo."));
    return lines;
}

std::string page_title(const LauncherView &v) {
    switch (v.page) {
    case Page::Instances:
        return tr(v.lang, "游戏实例", "Instances");
    case Page::Versions:
        return tr(v.lang, "版本库与下载", "Versions & Downloads");
    case Page::TestCenter:
        return tr(v.lang, "实机自动化测试中心", "Hardware Test Center");
    case Page::Logs:
        return tr(v.lang, "日志查看与 Wi-Fi 传输", "Logs & Wi-Fi Server");
    case Page::Settings:
        return tr(v.lang, "系统设置", "Settings");
    case Page::Details:
        return tr(v.lang, "实例详情", "Instance Details");
    case Page::Edit:
        return tr(v.lang, "编辑实例", "Edit Instance");
    case Page::Create:
        return tr(v.lang, "新建实例", "New Instance");
    case Page::Plan:
        return tr(v.lang, "启动前检查报告", "Pre-Launch Inspection");
    case Page::VersionDetails:
        return tr(v.lang, "版本管理", "Version Actions");
    case Page::Transfers:
        return tr(v.lang, "后台下载与校验任务", "Background Tasks");
    case Page::Archived:
        return tr(v.lang, "已归档实例", "Archived Instances");
    case Page::Import:
        return tr(v.lang, "导入 Prism 实例", "Import Prism Instance");
    case Page::ArchiveConfirm:
        return tr(v.lang, "确认归档实例", "Confirm Archive");
    }
    return {};
}

std::vector<HitBox> compute_hitboxes(const LauncherView &v) {
    std::vector<HitBox> hits;

    // Top bar task & LAN pills
    if (v.transfer.active)
        hits.push_back({HitKind::TaskPill, 0, {632, 16, 212, 40}});
    if (v.lan.running)
        hits.push_back({HitKind::Tab, int(Page::Logs), {420, 18, 200, 36}});

    // Sidebar 5 tabs
    if (is_home_tab(v.page)) {
        for (int i = 0; i < 5; ++i) {
            hits.push_back({HitKind::Tab, i, {kSidebarX + 10, kSidebarY + 14 + i * 74, kSidebarW - 20, 60}});
        }
    }

    // Main Workspace
    if (v.page == Page::Instances) {
        if (v.instances.empty()) {
            hits.push_back({HitKind::EmptyCreate, 0, {440, 444, 210, 48}});
        } else {
            unsigned start_idx = instances_start_row(v) * 2u;
            for (unsigned slot = 0; slot < 4 && start_idx + slot < v.instances.size(); ++slot) {
                unsigned idx = start_idx + slot;
                hits.push_back({HitKind::Row, int(idx), instance_card_rect(slot)});
            }
            for (int k = 0; k < 5; ++k) {
                hits.push_back({HitKind::InspectorAction, k, inspector_button_rect(unsigned(k))});
            }
        }
    } else if (v.page == Page::Versions) {
        hits.push_back({HitKind::VersionFilter, 0, {260, 142, 118, 34}});
        hits.push_back({HitKind::VersionFilter, 1, {388, 142, 118, 34}});
        hits.push_back({HitKind::VersionFilter, 2, {516, 142, 118, 34}});
        hits.push_back({HitKind::FooterY, 0, {960, 140, 134, 38}});
        hits.push_back({HitKind::FooterX, 0, {1106, 140, 134, 38}});
        auto indices = filtered_version_indices(v);
        unsigned start = v.cursor > 2 ? v.cursor - 2 : 0;
        for (unsigned n = start; n < indices.size() && n < start + 6; ++n) {
            int y = 192 + int(n - start) * 70;
            hits.push_back({HitKind::Row, int(n), {256, y, 984, 62}});
        }
    } else if (v.page == Page::TestCenter) {
        hits.push_back({HitKind::RunAllTests, 0, {816, 98, 180, 40}});
        hits.push_back({HitKind::ResumeTests, 0, {1006, 98, 124, 40}});
        hits.push_back({HitKind::ResetTests, 0, {1140, 98, 102, 40}});
        size_t total = v.autotest.steps.size();
        unsigned start = v.cursor > 2 ? v.cursor - 2 : 0;
        for (unsigned n = start; n < total && n < start + 5; ++n) {
            int y = 248 + int(n - start) * 72;
            hits.push_back({HitKind::Row, int(n), {256, y, 984, 64}});
        }
    } else if (v.page == Page::Logs) {
        hits.push_back({HitKind::ToggleLanServer, 0, {1042, 120, 196, 48}});
        for (int s = 0; s < 6; ++s) {
            hits.push_back({HitKind::LogSource, s, {258 + s * 150, 240, 142, 34}});
        }
        hits.push_back({HitKind::LogScrollUp, 0, {1174, 240, 32, 34}});
        hits.push_back({HitKind::LogScrollDown, 0, {1212, 240, 32, 34}});
    } else if (v.page == Page::Settings) {
        unsigned start = v.cursor > 2 ? v.cursor - 2 : 0;
        for (unsigned n = start; n < 10 && n < start + 6; ++n) {
            int y = 158 + int(n - start) * 74;
            hits.push_back({HitKind::Row, int(n), {256, y, 984, 64}});
        }
    } else if (v.page == Page::Edit || v.page == Page::Create) {
        for (int n = 0; n < 4; ++n)
            hits.push_back({HitKind::Row, n, {72, 168 + n * 86, 1136, 72}});
    } else if (v.page == Page::VersionDetails) {
        for (int n = 0; n < 3; ++n)
            hits.push_back({HitKind::Row, n, {72, 260 + n * 86, 1136, 72}});
    } else if (v.page == Page::Import) {
        for (int n = 0; n < 2; ++n)
            hits.push_back({HitKind::Row, n, {72, 276 + n * 90, 1136, 74}});
    } else if (v.page == Page::Archived) {
        unsigned start = v.cursor > 2 ? v.cursor - 2 : 0;
        for (unsigned n = start; n < v.archived_ids.size() && n < start + 6; ++n) {
            int y = 162 + int(n - start) * 74;
            hits.push_back({HitKind::Row, int(n), {72, y, 1136, 64}});
        }
    } else if (v.page == Page::ArchiveConfirm) {
        hits.push_back({HitKind::ModalCancel, 0, {410, 420, 210, 58}});
        hits.push_back({HitKind::ModalConfirm, 1, {660, 420, 210, 58}});
    } else if (v.page == Page::Details && v.selected_instance < v.instances.size()) {
        for (int n = 0; n < 6; ++n)
            hits.push_back({HitKind::Row, n, {460, 162 + n * 72, 760, 62}});
    }

    // Bottom controller bar hitboxes
    hits.push_back({HitKind::FooterBack, 0, {28, 668, 155, 36}});
    hits.push_back({HitKind::FooterConfirm, 0, {195, 668, 185, 36}});
    if (v.page == Page::Instances || v.page == Page::Versions)
        hits.push_back({HitKind::FooterX, 0, {395, 668, 225, 36}});
    else if (v.page == Page::TestCenter)
        hits.push_back({HitKind::RunAllTests, 0, {395, 668, 235, 36}});
    if (v.page == Page::Versions || v.page == Page::TestCenter || v.page == Page::Logs)
        hits.push_back({HitKind::FooterY, 0, {640, 668, 225, 36}});
    hits.push_back({HitKind::FooterClose, 0, {1115, 668, 145, 36}});

    return hits;
}

void draw_row_card(Canvas &c, Rect r, const std::string &title_txt, const std::string &sub_txt,
                   const std::string &right_txt, bool selected, bool focus_ring,
                   const Palette &pal, Color badge_bg = {0, 0, 0, 0}, Color badge_fg = {0, 0, 0, 0}) {
    if (selected)
        c.shadow_rounded(r.x, r.y, r.w, r.h, 12, 34);
    c.rounded_rect(r, 12, selected ? pal.selected : pal.card, true);
    if (selected && focus_ring)
        c.rounded_rect(r, 12, pal.accent, false, 3);
    else if (selected)
        c.rounded_rect(r, 12, pal.accent_dark, false, 2);
    else
        c.rounded_rect(r, 12, pal.line, false, 1);

    int left_pad = 18;
    int right_reserve = right_txt.empty() ? 36 : (badge_bg.a > 0 ? 250 : 340);
    if (sub_txt.empty()) {
        c.text(r.x + left_pad, r.y + (r.h - 24) / 2, title_txt, 22, pal.ink, r.w - right_reserve, true);
    } else {
        c.text(r.x + left_pad, r.y + 10, title_txt, 21, pal.ink, r.w - right_reserve, true);
        c.text(r.x + left_pad, r.y + 37, sub_txt, 15, pal.muted, r.w - right_reserve, true);
    }
    if (!right_txt.empty()) {
        if (badge_bg.a > 0) {
            int pw = std::clamp(c.measure_text(right_txt, 15) + 28, 90, 220);
            draw_pill(c, {r.x + r.w - pw - 16, r.y + (r.h - 30) / 2, pw, 30},
                      right_txt, 15, badge_bg, badge_fg);
        } else {
            c.text_right(r.x + r.w - 18, r.y + (r.h - 20) / 2, right_txt, 17,
                         selected ? pal.ink : pal.muted, 310, true);
        }
    }
}

void draw_scrollbar(Canvas &c, int x, int y, int h, unsigned start, unsigned visible,
                    unsigned total, const Palette &pal) {
    if (total <= visible || total == 0 || h <= 20)
        return;
    c.rounded_rect(x, y, 6, h, 3, pal.line, true);
    int thumb_h = std::max(24, int((uint64_t(h) * visible) / total));
    unsigned max_start = total - visible;
    int thumb_y = y + int((uint64_t(h - thumb_h) * std::min(start, max_start)) / std::max(1u, max_start));
    c.rounded_rect(x, thumb_y, 6, thumb_h, 3, pal.accent, true);
}

} // namespace

unsigned launcher_row_count(const LauncherView &v) {
    switch (v.page) {
    case Page::Instances:
        return unsigned(v.instances.size());
    case Page::Versions:
        return unsigned(filtered_version_indices(v).size());
    case Page::TestCenter:
        return unsigned(v.autotest.steps.size());
    case Page::Logs:
        return unsigned(v.log.size());
    case Page::Settings:
        return 10;
    case Page::Details:
        return 6;
    case Page::VersionDetails:
        return 3;
    case Page::Import:
    case Page::ArchiveConfirm:
        return 2;
    case Page::Archived:
        return unsigned(v.archived_ids.size());
    case Page::Edit:
    case Page::Create:
        return 4;
    case Page::Plan:
        return unsigned(plan_lines(v).size());
    case Page::Transfers:
        return 0;
    }
    return 0;
}

void draw_launcher(Canvas &c, const LauncherView &v) {
    const Palette pal = palette(v.dark);
    v.hitboxes = compute_hitboxes(v);
    std::vector<HitBox> footer_hits;

    c.clear(pal.bg);

    // Top Global Status Bar
    c.fill_rect(0, 0, 1280, 72, pal.panel);
    c.line(0, 72, 1280, 72, pal.line, 1);
    draw_block_icon(c, 22, 14, 44, pal.accent);
    c.text(78, 12, "Switchcraft", 26, pal.ink);
    c.text(78, 43, "Minecraft 26.4-snapshot-6 · OpenJDK 25 + Vulkan", 14, pal.muted);

    // Top-bar Wi-Fi pill if running
    if (v.lan.running && !v.lan.url.empty()) {
        std::string lan_label = "Wi-Fi: " + v.lan.ip + ":" + std::to_string(v.lan.port);
        draw_pill(c, {420, 18, 200, 36}, lan_label, 14, pal.ok_bg, pal.ok_fg);
    }

    // Top-bar Global Background Progress Pill
    if (v.transfer.active) {
        Rect tp{632, 16, 212, 40};
        c.rounded_rect(tp, 12, pal.card, true);
        c.rounded_rect(tp, 12, pal.accent, false, 2);
        double ratio = v.transfer.total ? std::min(1.0, double(v.transfer.bytes) / double(v.transfer.total)) : 0.35;
        int fill_w = std::max(8, int((tp.w - 16) * ratio));
        c.rounded_rect(tp.x + 8, tp.y + 28, tp.w - 16, 6, 3, pal.line, true);
        c.rounded_rect(tp.x + 8, tp.y + 28, fill_w, 6, 3, pal.accent, true);
        c.text(tp.x + 10, tp.y + 6, v.transfer.title, 14, pal.ink, tp.w - 20, true);
    }

    // Runtime mode badge
    Rect mode_rect{856, 18, 192, 36};
    if (v.applet_restricted) {
        draw_pill(c, mode_rect, tr(v.lang, "Applet · 内存受限", "Applet · Limited RAM"), 14,
                  pal.err_bg, pal.err_fg);
    } else {
        draw_pill(c, mode_rect, tr(v.lang, "完整内存 · App模式", "App Mode · Full RAM"), 14,
                  pal.ok_bg, pal.ok_fg);
    }

    // Language badge + Clock
    draw_pill(c, {1058, 18, 68, 36}, v.lang == Lang::ZhCN ? "中文" : "EN", 15, pal.elevated, pal.ink);
    c.text_right(1258, 25, v.preview ? "PREVIEW" : (v.clock.empty() ? "00:00" : v.clock),
                 18, pal.muted, 118, true);

    // Left Navigation Rail on Home Tabs
    if (is_home_tab(v.page)) {
        c.shadow_rounded(kSidebarX, kSidebarY, kSidebarW, kSidebarH, 16, 24);
        c.rounded_rect(kSidebarX, kSidebarY, kSidebarW, kSidebarH, 16, pal.panel, true);
        c.rounded_rect(kSidebarX, kSidebarY, kSidebarW, kSidebarH, 16,
                       v.focus == FocusZone::Sidebar ? pal.accent : pal.line, false,
                       v.focus == FocusZone::Sidebar ? 2 : 1);

        const char *tab_names[5] = {
            tr(v.lang, "游戏实例", "Instances"),
            tr(v.lang, "版本库", "Versions"),
            tr(v.lang, "实机测试", "Test Suite"),
            tr(v.lang, "日志与Wi-Fi", "Logs & Wi-Fi"),
            tr(v.lang, "系统设置", "Settings"),
        };
        for (unsigned i = 0; i < 5; ++i) {
            Rect r{kSidebarX + 10, kSidebarY + 14 + int(i) * 74, kSidebarW - 20, 60};
            bool active = (unsigned(v.page) == i);
            bool focused = (v.focus == FocusZone::Sidebar && v.sidebar_cursor == i);
            if (active || focused) {
                c.rounded_rect(r, 12, active ? pal.selected : pal.elevated, true);
                if (active)
                    c.rounded_rect(r.x + 4, r.y + 12, 5, r.h - 24, 3, pal.accent, true);
                if (focused)
                    c.rounded_rect(r, 12, pal.accent, false, 2);
            }
            c.text(r.x + 18, r.y + 18, tab_names[i], 21, active ? pal.accent : pal.ink, r.w - 30, true);
            if (i == 2 && !v.autotest.steps.empty()) {
                std::string badge = std::to_string(v.autotest.passed_count) + "/" +
                                    std::to_string(v.autotest.steps.size());
                draw_pill(c, {r.x + r.w - 58, r.y + 16, 48, 28}, badge, 13,
                          v.autotest.failed_count + v.autotest.crashed_count ? pal.err_bg : pal.elevated,
                          v.autotest.failed_count + v.autotest.crashed_count ? pal.err_fg : pal.muted);
            }
            if (i == 3 && v.lan.running) {
                c.circle(r.x + r.w - 18, r.y + 30, 6, pal.ok_fg, true);
            }
        }

        // Sidebar footer summary box
        Rect info{kSidebarX + 12, kSidebarY + kSidebarH - 134, kSidebarW - 24, 120};
        c.rounded_rect(info, 12, pal.card_alt, true);
        c.text(info.x + 12, info.y + 12, tr(v.lang, "架构核心 (3 NRO)", "3-NRO Stack"), 15, pal.accent);
        c.text(info.x + 12, info.y + 38, "OpenJDK 25 Zero", 15, pal.ink);
        c.text(info.x + 12, info.y + 60, "NVK Vulkan + SDL3", 14, pal.muted);
        c.text(info.x + 12, info.y + 88, tr(v.lang, "L / R 快速切换分页", "L / R switch tabs"), 13, pal.muted);
    }

    // Active Content Pane
    if (v.page == Page::Instances) {
        // Section header
        std::string hdr = tr(v.lang, "已配置实例", "Configured Instances");
        int hdr_w = c.measure_text(hdr, 26);
        c.text(kGridX + 4, 94, hdr, 26, pal.ink);
        draw_pill(c, {kGridX + 4 + hdr_w + 16, 96, 96, 30},
                  std::to_string(v.instances.size()) + tr(v.lang, " 个", " total"),
                  15, pal.elevated, pal.muted);

        if (v.instances.empty()) {
            c.rounded_rect(kMainX, kGridY, kMainW, kGridH, 16, pal.panel, true);
            c.rounded_rect(kMainX, kGridY, kMainW, kGridH, 16, pal.line, false, 1);
            draw_block_icon(c, kMainX + kMainW / 2 - 44, kGridY + 86, 88, pal.accent);
            c.text_centered({kMainX + 80, kGridY + 194, kMainW - 160, 40},
                            tr(v.lang, "还没有任何 Minecraft 实例", "Your first instance starts here"),
                            26, pal.ink);
            c.text_centered({kMainX + 80, kGridY + 240, kMainW - 160, 32},
                            tr(v.lang, "按 X 或点击下方按钮创建 26.4-snapshot-6 实例。",
                               "Press X or tap below to create a 26.4-snapshot-6 profile."),
                            18, pal.muted);
            Rect btn{440, 444, 210, 48};
            c.rounded_rect(btn, 12, pal.accent, true);
            c.text_centered(btn, tr(v.lang, "X  新建实例", "X  New Instance"), 19, pal.on_accent);
        } else {
            // 2-Column Scrollable Instance Grid
            c.push_clip({kGridX - 4, kGridY - 4, kGridW + 10, kGridH + 8});
            unsigned srow = instances_start_row(v);
            unsigned start_idx = srow * 2u;
            const Color icon_colors[] = {{28, 166, 152, 255}, {78, 124, 204, 255},
                                         {201, 122, 62, 255}, {140, 102, 204, 255}};
            for (unsigned slot = 0; slot < 4 && start_idx + slot < v.instances.size(); ++slot) {
                unsigned idx = start_idx + slot;
                const auto &inst = v.instances[idx];
                Rect cr = instance_card_rect(slot);
                bool card_selected = (idx == v.cursor);
                bool card_focused = (v.focus == FocusZone::Content && card_selected);
                c.shadow_rounded(cr.x, cr.y, cr.w, cr.h, 14, card_selected ? 45 : 22);
                c.rounded_rect(cr, 14, card_selected ? pal.selected : pal.card, true);
                if (card_focused)
                    c.rounded_rect(cr, 14, pal.accent, false, 3);
                else if (card_selected)
                    c.rounded_rect(cr, 14, pal.accent_dark, false, 2);
                else
                    c.rounded_rect(cr, 14, pal.line, false, 1);

                draw_block_icon(c, cr.x + 18, cr.y + 18, 50, icon_colors[idx % 4]);
                bool is_pinned = (inst.version == "26.4-snapshot-6");
                draw_pill(c, {cr.x + cr.w - 118, cr.y + 22, 100, 28},
                          is_pinned ? tr(v.lang, "目标快照", "Snapshot 6") : tr(v.lang, "独立实例", "Profile"),
                          13, is_pinned ? pal.ok_bg : pal.elevated,
                          is_pinned ? pal.ok_fg : pal.muted);

                c.text(cr.x + 18, cr.y + 84, inst.name, 22, pal.ink, cr.w - 36, true);
                c.text(cr.x + 18, cr.y + 116, inst.version.empty() ? "-" : inst.version,
                       16, pal.muted, cr.w - 36, true);

                c.line(cr.x + 16, cr.y + 154, cr.x + cr.w - 16, cr.y + 154, pal.line, 1);
                draw_pill(c, {cr.x + 18, cr.y + 170, 96, 30},
                          std::to_string(inst.heap_mib) + " MiB", 14, pal.elevated, pal.ink);
                c.text_right(cr.x + cr.w - 18, cr.y + 176, "Vulkan / J25", 14, pal.accent, 140, true);
            }
            c.pop_clip();

            unsigned total_rows = (unsigned(v.instances.size()) + 1u) / 2u;
            draw_scrollbar(c, kGridX + kGridW - 6, kGridY + 8, kGridH - 20, srow, 2, total_rows, pal);

            // Right Instance Inspector Panel
            unsigned inspect_idx = (v.focus == FocusZone::Content && v.cursor < v.instances.size())
                                       ? v.cursor
                                       : std::min<unsigned>(v.selected_instance, unsigned(v.instances.size() - 1));
            const auto &sel = v.instances[inspect_idx];
            c.shadow_rounded(kInspectorX, kInspectorY, kInspectorW, kInspectorH, 16, 28);
            c.rounded_rect(kInspectorX, kInspectorY, kInspectorW, kInspectorH, 16, pal.panel, true);
            c.rounded_rect(kInspectorX, kInspectorY, kInspectorW, kInspectorH, 16,
                           v.focus == FocusZone::Inspector ? pal.accent : pal.line, false,
                           v.focus == FocusZone::Inspector ? 2 : 1);

            draw_block_icon(c, kInspectorX + 20, kInspectorY + 20, 62, icon_colors[inspect_idx % 4]);
            c.text(kInspectorX + 96, kInspectorY + 20, sel.name, 24, pal.ink, kInspectorW - 116, true);
            c.text(kInspectorX + 96, kInspectorY + 52, sel.version + " · " + std::to_string(sel.heap_mib) + " MiB",
                   16, pal.muted, kInspectorW - 116, true);
            draw_pill(c, {kInspectorX + 20, kInspectorY + 98, kInspectorW - 40, 32},
                      tr(v.lang, "后端: OpenJDK 25 Zero + NVK Vulkan (Demo)",
                         "Runtime: OpenJDK 25 Zero + NVK Vulkan"),
                      14, pal.elevated, pal.ink);
            c.text(kInspectorX + 20, kInspectorY + 144,
                   tr(v.lang, "独立存档与配置 · 非游戏版权资源", "Isolated saves & config · Safe metadata"),
                   15, pal.muted, kInspectorW - 40, true);
            c.text(kInspectorX + 20, kInspectorY + 174,
                   v.focus == FocusZone::Inspector
                       ? tr(v.lang, "当前焦点：操作面板 (← 返回网格)", "Focus: Inspector (Left returns to grid)")
                       : tr(v.lang, "按 A 或 → 进入右侧操作面板", "Press A or Right to focus Inspector"),
                   14, pal.accent, kInspectorW - 40, true);
            c.line(kInspectorX + 20, kInspectorY + 214, kInspectorX + kInspectorW - 20, kInspectorY + 214, pal.line, 1);

            const char *btn_labels[5] = {
                tr(v.lang, "启动体验版 (Launch Demo)", "Launch 26.4-snapshot-6 Demo"),
                tr(v.lang, "检查启动计划与缺失项", "Inspect Launch Plan"),
                tr(v.lang, "编辑实例名称与内存", "Edit Name, Version & RAM"),
                tr(v.lang, "克隆配置为新实例", "Duplicate Settings"),
                tr(v.lang, "移入归档 (保留存档)", "Archive Instance"),
            };
            for (unsigned k = 0; k < 5; ++k) {
                Rect br = inspector_button_rect(k);
                bool primary = (k == 0);
                bool on = (v.focus == FocusZone::Inspector && v.inspector_cursor == k);
                Color bg = primary ? pal.accent : (on ? pal.selected : pal.card);
                Color fg = primary ? pal.on_accent : pal.ink;
                c.rounded_rect(br, 10, bg, true);
                if (on)
                    c.rounded_rect(br, 10, primary ? pal.ink : pal.accent, false, 3);
                else if (!primary)
                    c.rounded_rect(br, 10, pal.line, false, 1);
                c.text_centered(br, btn_labels[k], 17, fg, true);
            }
        }
    } else if (v.page == Page::Versions) {
        c.rounded_rect(kMainX, kMainY, kMainW, kMainH, 16, pal.panel, true);
        c.rounded_rect(kMainX, kMainY, kMainW, kMainH, 16, pal.line, false, 1);
        c.text(kMainX + 20, kMainY + 12, page_title(v), 25, pal.ink);
        c.text(kMainX + 260, kMainY + 18,
               tr(v.lang, "共享资源下载与 SHA-1 完整性验证", "Shared assets & SHA-1 integrity verification"),
               16, pal.muted, 540, true);

        const char *filters[3] = {
            tr(v.lang, "全部版本", "All"),
            tr(v.lang, "快照版", "Snapshots"),
            tr(v.lang, "正式版", "Releases"),
        };
        for (int f = 0; f < 3; ++f) {
            Rect fr{260 + f * 128, 142, 118, 34};
            bool on = (v.version_filter == f);
            draw_pill(c, fr, filters[f], 15, on ? pal.accent : pal.elevated, on ? pal.on_accent : pal.ink);
        }
        c.rounded_rect(960, 140, 134, 38, 10, pal.elevated, true);
        c.text_centered({960, 140, 134, 38}, tr(v.lang, "Y 刷新目录", "Y Refresh"), 15, pal.ink);
        c.rounded_rect(1106, 140, 134, 38, 10, pal.accent, true);
        c.text_centered({1106, 140, 134, 38}, tr(v.lang, "X 新建实例", "X New"), 15, pal.on_accent);

        auto indices = filtered_version_indices(v);
        if (indices.empty()) {
            c.text(280, 250, tr(v.lang, "未发现可用版本。", "No matching versions found."), 24, pal.ink);
            c.text(280, 290, tr(v.lang, "按 Y 联网刷新版本目录，或在设置中更改共享目录。",
                               "Press Y to fetch catalog, or adjust shared root in Settings."),
                   18, pal.muted);
        } else {
            unsigned start = v.cursor > 2 ? v.cursor - 2 : 0;
            for (unsigned n = start; n < indices.size() && n < start + 6; ++n) {
                const auto &ver = v.versions[indices[n]];
                bool pinned = (ver.id == "26.4-snapshot-6");
                std::string label = pinned ? (ver.id + tr(v.lang, " ★ 目标版本", " ★ Target")) : ver.id;
                std::string sub = std::string(tr(v.lang, "类型: ", "Type: ")) + ver.type;
                std::string status = ver.installed
                                         ? tr(v.lang, "已安装就绪", "Installed")
                                         : (ver.cached ? tr(v.lang, "元数据已缓存", "Cached")
                                                       : tr(v.lang, "可在线下载", "Available"));
                Color bg = ver.installed ? pal.ok_bg : (ver.cached ? pal.warn_bg : pal.elevated);
                Color fg = ver.installed ? pal.ok_fg : (ver.cached ? pal.warn_fg : pal.muted);
                draw_row_card(c, {256, 192 + int(n - start) * 70, 976, 62}, label, sub, status,
                              n == v.cursor, v.focus == FocusZone::Content, pal, bg, fg);
            }
            draw_scrollbar(c, 1242, 196, 412, start, 6, unsigned(indices.size()), pal);
        }
    } else if (v.page == Page::TestCenter) {
        c.rounded_rect(kMainX, kMainY, kMainW, kMainH, 16, pal.panel, true);
        c.rounded_rect(kMainX, kMainY, kMainW, kMainH, 16, pal.line, false, 1);

        c.text(262, 102, tr(v.lang, "实机全自动诊断队列 (13步独立进程)",
                            "On-Device AutoTest Queue (13 Isolated Processes)"),
               22, pal.ink, 540, true);

        // Action buttons
        Rect b_all{816, 98, 180, 40}, b_res{1006, 98, 124, 40}, b_clr{1140, 98, 102, 40};
        c.rounded_rect(b_all, 10, pal.accent, true);
        c.text_centered(b_all, tr(v.lang, "X 一键全部测试", "X Run All (13)"), 15, pal.on_accent);
        c.rounded_rect(b_res, 10, pal.elevated, true);
        c.text_centered(b_res, tr(v.lang, "Y 断点继续", "Y Resume"), 15, pal.ink);
        c.rounded_rect(b_clr, 10, pal.card_alt, true);
        c.rounded_rect(b_clr, 10, pal.line, false, 1);
        c.text_centered(b_clr, tr(v.lang, "清空记录", "Reset"), 14, pal.muted);

        // 4 Summary stat cards
        struct Stat { const char *lbl; unsigned val; Color fg; Color bg; };
        unsigned rem = unsigned(v.autotest.steps.size()) - v.autotest.passed_count -
                       v.autotest.failed_count - v.autotest.crashed_count;
        Stat stats[4] = {
            {tr(v.lang, "已通过 PASS", "Passed"), v.autotest.passed_count, pal.ok_fg, pal.ok_bg},
            {tr(v.lang, "失败 FAIL", "Failed"), v.autotest.failed_count, pal.err_fg, pal.err_bg},
            {tr(v.lang, "中断/崩溃 CRASH", "Crashed"), v.autotest.crashed_count, pal.warn_fg, pal.warn_bg},
            {tr(v.lang, "未测/待运行", "Remaining"), rem, pal.ink, pal.card_alt},
        };
        for (int i = 0; i < 4; ++i) {
            Rect sr{256 + i * 248, 152, 234, 80};
            c.rounded_rect(sr, 12, stats[i].bg, true);
            c.text(sr.x + 14, sr.y + 10, stats[i].lbl, 14, stats[i].fg);
            c.text(sr.x + 14, sr.y + 36, std::to_string(stats[i].val), 28, stats[i].fg);
        }

        const auto &steps = v.autotest.steps;
        unsigned start = v.cursor > 2 ? v.cursor - 2 : 0;
        for (unsigned n = start; n < steps.size() && n < start + 5; ++n) {
            const auto &st = steps[n];
            std::string title_line = std::to_string(n + 1) + ". " +
                                     (v.lang == Lang::ZhCN ? st.title_zh : st.title_en);
            std::string sub = "[" + st.target_nro + "]  " +
                              (st.detail.empty() ? st.id : st.detail);
            std::string status_txt = st.status;
            if (st.elapsed_ms > 0)
                status_txt += " · " + std::to_string(st.elapsed_ms) + "ms";
            Color sbg = pal.elevated, sfg = pal.muted;
            if (st.status == "pass") {
                sbg = pal.ok_bg;
                sfg = pal.ok_fg;
            } else if (st.status == "fail" || st.status == "crashed") {
                sbg = pal.err_bg;
                sfg = pal.err_fg;
            } else if (st.status == "running" || st.status == "pending") {
                sbg = pal.warn_bg;
                sfg = pal.warn_fg;
            }
            draw_row_card(c, {256, 248 + int(n - start) * 72, 976, 64}, title_line, sub, status_txt,
                          n == v.cursor, v.focus == FocusZone::Content, pal, sbg, sfg);
        }
        draw_scrollbar(c, 1242, 252, 352, start, 5, unsigned(steps.size()), pal);
    } else if (v.page == Page::Logs) {
        c.rounded_rect(kMainX, kMainY, kMainW, kMainH, 16, pal.panel, true);
        c.rounded_rect(kMainX, kMainY, kMainW, kMainH, 16, pal.line, false, 1);

        // LAN Server hero card
        Rect hero{256, 100, 992, 124};
        c.rounded_rect(hero, 14, v.lan.running ? pal.selected : pal.card_alt, true);
        c.rounded_rect(hero, 14, v.lan.running ? pal.accent : pal.line, false, 2);
        c.text(276, 112, tr(v.lang, "免拔卡 Wi-Fi 局域网日志服务", "SD-Pull-Free Wi-Fi Log Server"), 21, pal.ink);
        std::string url_str = v.lan.running ? v.lan.url
                                            : tr(v.lang, "未开启 — 点击或按 Y 启动 HTTP 服务 (端口 8080)",
                                                 "Stopped — Press Y or tap button to start HTTP (:8080)");
        c.text(276, 144, url_str, 22, v.lan.running ? pal.accent : pal.muted, 740, true);
        c.text(276, 182,
               tr(v.lang,
                  "手机/电脑连接同一 Wi-Fi 后用浏览器打开上述地址，可直接浏览日志并一键下载 switchcraft-feedback.zip",
                  "Open this URL from phone/PC on the same Wi-Fi to browse logs or download feedback.zip"),
               14, pal.muted, 740, true);
        Rect tbtn{1042, 120, 196, 48};
        c.rounded_rect(tbtn, 12, v.lan.running ? pal.err_bg : pal.accent, true);
        c.text_centered(tbtn,
                        v.lan.running ? tr(v.lang, "Y 停止服务", "Y Stop Server")
                                      : tr(v.lang, "Y 启动服务", "Y Start Wi-Fi"),
                        16, v.lan.running ? pal.err_fg : pal.on_accent);
        if (v.lan.running) {
            c.text_centered({1042, 178, 196, 28},
                            tr(v.lang, "已响应请求: ", "Requests: ") + std::to_string(v.lan.requests_served),
                            14, pal.muted);
        }

        // Log Source Selector Tabs
        const char *sources[6] = {"Launcher", "AutoTest", "Java25", "Diagnostics", "VM Stdout", "VM Stderr"};
        for (int s = 0; s < 6; ++s) {
            Rect sr{258 + s * 150, 240, 142, 34};
            bool on = (v.log_source == unsigned(s));
            draw_pill(c, sr, sources[s], 14, on ? pal.accent : pal.elevated, on ? pal.on_accent : pal.ink);
        }
        c.rounded_rect(1174, 240, 32, 34, 8, pal.elevated, true);
        c.text_centered({1174, 240, 32, 34}, "▲", 14, pal.ink);
        c.rounded_rect(1212, 240, 32, 34, 8, pal.elevated, true);
        c.text_centered({1212, 240, 32, 34}, "▼", 14, pal.ink);

        // Log viewport
        Rect logbox{256, 286, 992, 310};
        c.rounded_rect(logbox, 12, pal.bg, true);
        c.rounded_rect(logbox, 12, pal.line, false, 1);
        c.push_clip({logbox.x + 8, logbox.y + 8, logbox.w - 24, logbox.h - 16});
        constexpr unsigned kVisibleLines = 12;
        unsigned total = unsigned(v.log.size());
        unsigned start = 0;
        if (total > kVisibleLines)
            start = std::min(v.log_scroll, total - kVisibleLines);
        for (unsigned n = start; n < total && n < start + kVisibleLines; ++n) {
            int ly = logbox.y + 12 + int(n - start) * 24;
            c.text(logbox.x + 14, ly, v.log[n], 16, pal.ink, logbox.w - 40, true);
        }
        if (v.log.empty())
            c.text(logbox.x + 20, logbox.y + 24, tr(v.lang, "（当前日志文件暂无内容）", "(Log file empty or not yet created.)"),
                   17, pal.muted);
        c.pop_clip();
        draw_scrollbar(c, logbox.x + logbox.w - 10, logbox.y + 10, logbox.h - 20,
                       start, kVisibleLines, total, pal);
    } else if (v.page == Page::Settings) {
        c.rounded_rect(kMainX, kMainY, kMainW, kMainH, 16, pal.panel, true);
        c.rounded_rect(kMainX, kMainY, kMainW, kMainH, 16, pal.line, false, 1);
        c.text(262, 104, page_title(v), 25, pal.ink);
        const std::string theme_val = v.theme_mode == ThemeMode::Auto
                                          ? tr(v.lang, "跟随系统 (Auto)", "System Auto")
                                          : (v.theme_mode == ThemeMode::Dark
                                                 ? tr(v.lang, "深色暗夜 (Dark)", "Dark")
                                                 : tr(v.lang, "明亮简洁 (Light)", "Light"));
        const std::string names[10] = {
            tr(v.lang, "界面语言 (Language)", "UI Language"),
            tr(v.lang, "外观主题 (Appearance)", "Appearance Theme"),
            tr(v.lang, "默认 Java 内存上限", "Default Java Heap"),
            tr(v.lang, "共享 Minecraft 根目录", "Shared Minecraft Root"),
            tr(v.lang, "保存偏好设置到 SD", "Save Preferences to SD"),
            tr(v.lang, "重新扫描本地实例与版本", "Rescan Local Library"),
            tr(v.lang, "联网刷新官方版本目录", "Refresh Online Catalog"),
            tr(v.lang, "导入外部 Prism 实例", "Import Prism Instance"),
            tr(v.lang, "查看与恢复已归档实例", "Archived Instances"),
            tr(v.lang, "重置实机自动测试记录", "Reset AutoTest Records"),
        };
        const std::string values[10] = {
            v.lang == Lang::ZhCN ? "简体中文 / 中文 (←/→切换)" : "English (Left/Right)",
            theme_val,
            std::to_string(v.default_heap) + " MiB",
            v.shared_root,
            tr(v.lang, "A 保存", "A Save"),
            tr(v.lang, "A 扫描", "A Scan"),
            tr(v.lang, "A 联网获取", "A Connect"),
            tr(v.lang, "打开导入页面", "Open Import"),
            std::to_string(v.archived_ids.size()) + tr(v.lang, " 个已归档", " archived"),
            tr(v.lang, "A 清空记录", "A Reset"),
        };
        unsigned start = v.cursor > 2 ? v.cursor - 2 : 0;
        for (unsigned n = start; n < 10 && n < start + 6; ++n) {
            draw_row_card(c, {256, 158 + int(n - start) * 74, 976, 64}, names[n], {}, values[n],
                          v.cursor == n, v.focus == FocusZone::Content, pal);
        }
        draw_scrollbar(c, 1242, 162, 434, start, 6, 10, pal);
    } else {
        // Subpages / Overlays
        c.shadow_rounded(48, 88, 1184, 550, 16, 30);
        c.rounded_rect(48, 88, 1184, 550, 16, pal.panel, true);
        c.rounded_rect(48, 88, 1184, 550, 16, pal.line, false, 1);
        c.text(72, 108, page_title(v), 28, pal.ink);

        if (v.page == Page::Details && v.selected_instance < v.instances.size()) {
            const auto &inst = v.instances[v.selected_instance];
            draw_block_icon(c, 76, 174, 112, pal.accent);
            c.text(76, 310, inst.name, 26, pal.ink, 350, true);
            c.text(76, 350, inst.version, 18, pal.muted, 350, true);
            c.text(76, 384, std::to_string(inst.heap_mib) + " MiB Java Heap", 17, pal.muted);
            const char *names[6] = {
                tr(v.lang, "检查启动计划与缺失项", "Check Installation"),
                tr(v.lang, "编辑实例配置", "Edit Instance"),
                tr(v.lang, "克隆设置到新实例", "Duplicate Settings"),
                tr(v.lang, "启动体验版 (Launch Demo)", "Play 26.4-snapshot-6 Demo"),
                tr(v.lang, "归档此实例", "Archive Instance"),
                tr(v.lang, "返回实例网格", "Back to Instances"),
            };
            const char *vals[6] = {"Inspect JSON", "Name / Version / Heap", "Copy config",
                                   "Java 25 + Vulkan", "Keeps saves", ""};
            for (unsigned n = 0; n < 6; ++n)
                draw_row_card(c, {460, 162 + int(n) * 72, 744, 62}, names[n], {}, vals[n],
                              v.cursor == n, true, pal);
        } else if (v.page == Page::Edit || v.page == Page::Create) {
            const std::string ver_label = v.draft.version.empty()
                                              ? tr(v.lang, "未选择版本", "No version selected")
                                              : v.draft.version;
            draw_row_card(c, {72, 168, 1136, 72}, tr(v.lang, "实例名称 (A 唤起键盘)", "Instance Name (A Keyboard)"),
                          {}, v.draft.name, v.cursor == 0, true, pal);
            draw_row_card(c, {72, 254, 1136, 72}, tr(v.lang, "Minecraft 版本 (←/→ 切换)", "Minecraft Version (Left/Right)"),
                          {}, ver_label, v.cursor == 1, true, pal);
            draw_row_card(c, {72, 340, 1136, 72}, tr(v.lang, "Java 堆内存上限 (←/→ 步进)", "Java Heap Memory (Left/Right)"),
                          {}, std::to_string(v.draft.heap_mib) + " MiB", v.cursor == 2, true, pal);
            draw_row_card(c, {72, 426, 1136, 72},
                          v.page == Page::Create ? tr(v.lang, "创建实例并检查资源", "Create Instance")
                                                 : tr(v.lang, "保存实例修改", "Save Changes"),
                          {}, tr(v.lang, "A 确认执行", "A Confirm"), v.cursor == 3, true, pal,
                          pal.accent, pal.on_accent);
        } else if (v.page == Page::Plan) {
            auto lines = plan_lines(v);
            c.text(72, 148,
                   tr(v.lang, "上下方向键可滚动完整检查详情，按 A 导出 launch-plan.json",
                      "Use Up/Down to scroll full inspection details; A exports launch-plan.json"),
                   17, pal.muted, 1100, true);
            Rect box{72, 184, 1136, 420};
            c.rounded_rect(box, 12, pal.bg, true);
            c.push_clip({box.x + 8, box.y + 8, box.w - 28, box.h - 16});
            unsigned start = std::min<unsigned>(v.plan_scroll, lines.size() > 14 ? unsigned(lines.size() - 14) : 0);
            for (unsigned n = start; n < lines.size() && n < start + 14; ++n) {
                c.text(box.x + 18, box.y + 16 + int(n - start) * 28, lines[n], 17, pal.ink, box.w - 48, true);
            }
            c.pop_clip();
            draw_scrollbar(c, box.x + box.w - 10, box.y + 10, box.h - 20, start, 14, unsigned(lines.size()), pal);
        } else if (v.page == Page::VersionDetails) {
            std::string ver = v.selected_version < v.versions.size() ? v.versions[v.selected_version].id : "-";
            c.text(72, 162, ver, 30, pal.ink);
            c.text(72, 206, tr(v.lang, "共享文件经 SHA-1 验证存储，实例存档彼此隔离。",
                               "Shared files are SHA-1 verified; instance worlds remain isolated."),
                   18, pal.muted);
            draw_row_card(c, {72, 260, 1136, 72}, tr(v.lang, "下载并校验游戏资源", "Install / Repair Files"),
                          {}, "HTTPS + SHA-1", v.cursor == 0, true, pal, pal.accent, pal.on_accent);
            draw_row_card(c, {72, 346, 1136, 72}, tr(v.lang, "使用该版本新建实例", "Create Instance With Version"),
                          {}, tr(v.lang, "自动补全缺失文件", "Auto-prepare"), v.cursor == 1, true, pal);
            draw_row_card(c, {72, 432, 1136, 72}, tr(v.lang, "仅校验本地已有缓存 (只读)", "Verify Local Cache Only"),
                          {}, tr(v.lang, "不触发下载", "Offline verify"), v.cursor == 2, true, pal);
        } else if (v.page == Page::Transfers) {
            c.text(72, 166, v.transfer.title, 28, pal.ink, 1100, true);
            std::string st = v.transfer.active
                                 ? tr(v.lang, "正在执行...", "Running...")
                                 : (v.transfer.cancelled
                                        ? tr(v.lang, "已安全取消", "Cancelled")
                                        : (v.transfer.failed ? tr(v.lang, "任务失败", "Failed")
                                                             : tr(v.lang, "任务完成", "Completed")));
            draw_pill(c, {72, 212, 160, 32}, st, 15,
                      v.transfer.failed ? pal.err_bg : (v.transfer.active ? pal.warn_bg : pal.ok_bg),
                      v.transfer.failed ? pal.err_fg : (v.transfer.active ? pal.warn_fg : pal.ok_fg));
            c.text(72, 266, v.transfer.message, 20, pal.ink, 1120, true);
            c.rounded_rect(72, 322, 1136, 22, 11, pal.line, true);
            if (v.transfer.total > 0) {
                int fw = int(std::min(1.0, double(v.transfer.bytes) / double(v.transfer.total)) * 1136.0);
                if (fw > 0)
                    c.rounded_rect(72, 322, std::max(14, fw), 22, 11, pal.accent, true);
            }
            std::string bytes = v.transfer.total
                                    ? byte_label(v.transfer.bytes) + " / " + byte_label(v.transfer.total)
                                    : (v.transfer.bytes ? byte_label(v.transfer.bytes)
                                                        : tr(v.lang, "准备中...", "Preparing..."));
            c.text(72, 366, bytes, 20, pal.muted);
            if (!v.transfer.error.empty())
                c.text_wrapped(72, 412, 1120, 26, 3, v.transfer.error, 18, pal.err_fg);
            c.text(72, 540,
                   v.transfer.active ? tr(v.lang, "按 B 安全取消，已校验缓存会保留。", "B cancels safely; verified cache is kept.")
                                     : tr(v.lang, "按 A 或 B 返回上一页。", "Press A or B to return."),
                   18, pal.muted);
        } else if (v.page == Page::Archived) {
            if (v.archived_ids.empty())
                c.text(72, 180, tr(v.lang, "当前没有已归档实例。", "No archived instances."), 22, pal.muted);
            unsigned start = v.cursor > 2 ? v.cursor - 2 : 0;
            for (unsigned n = start; n < v.archived_names.size() && n < start + 6; ++n) {
                draw_row_card(c, {72, 162 + int(n - start) * 74, 1136, 64}, v.archived_names[n], {},
                              tr(v.lang, "A 恢复实例", "A Restore"), v.cursor == n, true, pal);
            }
        } else if (v.page == Page::Import) {
            c.text(72, 168, tr(v.lang, "从 SD 卡导入 Prism Launcher 实例目录（仅复制，不改动源目录）。",
                               "Copy saves/configs from an existing Prism instance directory."),
                   19, pal.muted, 1120, true);
            draw_row_card(c, {72, 276, 1136, 74}, tr(v.lang, "源目录路径", "Source Directory"), {},
                          v.import_path.empty() ? tr(v.lang, "A 输入路径", "A Enter path") : v.import_path,
                          v.cursor == 0, true, pal);
            draw_row_card(c, {72, 366, 1136, 74}, tr(v.lang, "开始导入并验证", "Import Instance"), {},
                          "A Confirm", v.cursor == 1, true, pal, pal.accent, pal.on_accent);
        } else if (v.page == Page::ArchiveConfirm) {
            auto name = v.selected_instance < v.instances.size() ? v.instances[v.selected_instance].name : "-";
            c.text(72, 182, trs(v.lang, "确定要归档实例 " + name + " 吗？", "Archive instance \"" + name + "\"?"),
                   26, pal.ink, 1120, true);
            c.text(72, 236, tr(v.lang, "实例及其存档将被移动至归档目录（不会删除数据，可随时在设置中恢复）。",
                               "Its folder and saves will move to the archive and can be restored anytime from Settings."),
                   19, pal.muted, 1120, true);
            Rect b0{410, 420, 210, 58}, b1{660, 420, 210, 58};
            c.rounded_rect(b0, 12, v.cursor == 0 ? pal.selected : pal.card, true);
            c.rounded_rect(b0, 12, v.cursor == 0 ? pal.accent : pal.line, false, v.cursor == 0 ? 3 : 1);
            c.text_centered(b0, tr(v.lang, "取消", "Cancel"), 20, pal.ink);
            c.rounded_rect(b1, 12, v.cursor == 1 ? pal.err_bg : pal.card, true);
            c.rounded_rect(b1, 12, v.cursor == 1 ? pal.err_fg : pal.line, false, v.cursor == 1 ? 3 : 1);
            c.text_centered(b1, tr(v.lang, "确认归档", "Archive"), 20, v.cursor == 1 ? pal.err_fg : pal.ink);
        }
    }

    // Notice banner if present
    if (!v.notice.empty()) {
        int nx = is_home_tab(v.page) ? 244 : 48;
        int nw = is_home_tab(v.page) ? 1016 : 1184;
        c.rounded_rect(nx, 606, nw, 32, 8, pal.selected, true);
        c.rounded_rect(nx, 606, nw, 32, 8, pal.accent_dark, false, 1);
        c.text(nx + 14, 613, v.notice, 15, pal.ink, nw - 28, true);
    }

    // Bottom Controller Bar
    c.fill_rect(0, 652, 1280, 68, pal.panel);
    c.line(0, 652, 1280, 652, pal.line, 1);
    draw_key_hint(c, 28, 668, "B",
                  (v.page == Page::Transfers && v.transfer.active)
                      ? tr(v.lang, "取消", "Cancel")
                      : tr(v.lang, "返回", "Back"),
                  pal, footer_hits, HitKind::FooterBack);
    draw_key_hint(c, 195, 668, "A",
                  v.page == Page::Plan ? tr(v.lang, "导出报告", "Export") : tr(v.lang, "确认", "Select"),
                  pal, footer_hits, HitKind::FooterConfirm);
    if (v.page == Page::Instances || v.page == Page::Versions) {
        draw_key_hint(c, 395, 668, "X", tr(v.lang, "新建实例", "New Instance"),
                      pal, footer_hits, HitKind::FooterX);
    } else if (v.page == Page::TestCenter) {
        draw_key_hint(c, 395, 668, "X", tr(v.lang, "一键全部测试", "Run All Tests"),
                      pal, footer_hits, HitKind::RunAllTests);
    }
    if (v.page == Page::Versions) {
        draw_key_hint(c, 640, 668, "Y", tr(v.lang, "刷新目录", "Refresh"),
                      pal, footer_hits, HitKind::FooterY);
    } else if (v.page == Page::TestCenter) {
        draw_key_hint(c, 640, 668, "Y", tr(v.lang, "继续测试", "Resume"),
                      pal, footer_hits, HitKind::ResumeTests);
    } else if (v.page == Page::Logs) {
        draw_key_hint(c, 640, 668, "Y", tr(v.lang, "切换 Wi-Fi 服务", "Toggle Wi-Fi"),
                      pal, footer_hits, HitKind::FooterY);
    }
    draw_key_hint(c, 1115, 668, "+", tr(v.lang, "退出", "Exit"), pal, footer_hits, HitKind::FooterClose);
}

HitBox launcher_hit_box(const LauncherView &v, int x, int y) {
    v.hitboxes = compute_hitboxes(v);
    for (auto it = v.hitboxes.rbegin(); it != v.hitboxes.rend(); ++it) {
        if (it->rect.contains(x, y))
            return *it;
    }
    return {};
}

int launcher_hit(const LauncherView &v, int x, int y) {
    auto hb = launcher_hit_box(v, x, y);
    switch (hb.kind) {
    case HitKind::Tab:
        return -10 - hb.index;
    case HitKind::FooterBack:
        return -20;
    case HitKind::FooterConfirm:
        return -21;
    case HitKind::FooterX:
    case HitKind::EmptyCreate:
        return -22;
    case HitKind::FooterClose:
        return -23;
    case HitKind::FooterY:
        return -24;
    case HitKind::Row:
        return hb.index;
    case HitKind::ModalCancel:
        return 0;
    case HitKind::ModalConfirm:
        return 1;
    default:
        return -1;
    }
}

} // namespace sc::ui
