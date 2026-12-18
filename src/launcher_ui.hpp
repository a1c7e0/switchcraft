#pragma once
#include "autotest.hpp"
#include "instances.hpp"
#include "lan_server.hpp"
#include "ui_canvas.hpp"
#include "ui_i18n.hpp"
#include <vector>

namespace sc::ui {

enum class Page {
    Instances = 0,
    Versions = 1,
    TestCenter = 2,
    Logs = 3,
    Settings = 4,
    Details = 5,
    Edit = 6,
    Create = 7,
    Plan = 8,
    VersionDetails = 9,
    Transfers = 10,
    Archived = 11,
    Import = 12,
    ArchiveConfirm = 13,
    // Keep legacy enum aliases after distinct entries so auto-increment never collides.
    Diagnostics = TestCenter,
    Log = Logs
};

enum class FocusZone { Sidebar, Content, Inspector };

enum class ThemeMode { Auto = 0, Dark = 1, Light = 2 };

enum class HitKind {
    None,
    Tab,
    Row,
    InspectorAction,
    FooterBack,
    FooterConfirm,
    FooterX,
    FooterY,
    FooterClose,
    TaskPill,
    EmptyCreate,
    RunAllTests,
    ResumeTests,
    ResetTests,
    ToggleLanServer,
    LogSource,
    LogScrollUp,
    LogScrollDown,
    VersionFilter,
    ModalCancel,
    ModalConfirm
};

struct HitBox {
    HitKind kind = HitKind::None;
    int index = 0;
    Rect rect{};
};

struct VersionRow {
    std::string id, type;
    bool installed = false, cached = false;
};

struct TransferView {
    std::string title, message, error;
    uint64_t bytes = 0, total = 0;
    bool active = false, failed = false, completed = false, cancelled = false;
};

struct LauncherView {
    Page page = Page::Instances;
    FocusZone focus = FocusZone::Content;
    Lang lang = Lang::ZhCN;
    ThemeMode theme_mode = ThemeMode::Auto;

    std::vector<Instance> instances;
    std::vector<VersionRow> versions;
    int version_filter = 0; // 0=All, 1=Snapshot, 2=Release

    unsigned cursor = 0;
    unsigned sidebar_cursor = 0;
    unsigned inspector_cursor = 0;
    unsigned selected_instance = 0;
    unsigned selected_version = 0;
    unsigned log_source = 0;
    unsigned log_scroll = 0;
    unsigned plan_scroll = 0;

    std::string shared_root, notice, clock;
    unsigned default_heap = 512;
    bool dark = true;
    bool preview = false;
    bool applet_restricted = false;
    uint64_t mem_total_mib = 0;
    uint64_t mem_used_mib = 0;

    Instance draft;
    Json plan;
    std::vector<std::string> log;
    std::vector<std::string> archived_names, archived_ids;
    std::string import_path;
    TransferView transfer;
    AutoTestSuiteState autotest;
    LanServerStatus lan;

    mutable std::vector<HitBox> hitboxes;
};

void draw_launcher(Canvas &canvas, const LauncherView &view);

// Single-source-of-truth hitbox query used by both GUI and touch handling.
HitBox launcher_hit_box(const LauncherView &view, int x, int y);

// Legacy integer hit mapping:
//   -10..-14: sidebar tabs (0..4)
//   -20: Back, -21: Confirm, -22: X/New, -23: Close, -24: Y/Refresh
//   >=0: content row / card index
int launcher_hit(const LauncherView &view, int x, int y);

unsigned launcher_row_count(const LauncherView &view);

} // namespace sc::ui
