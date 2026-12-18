#include "launcher_controller.hpp"
#include <algorithm>
#include <array>

namespace sc::ui {
namespace {

const std::array<Page, 5> kTabs{Page::Instances, Page::Versions, Page::TestCenter,
                                Page::Logs, Page::Settings};

bool is_home(Page p) {
    return std::find(kTabs.begin(), kTabs.end(), p) != kTabs.end();
}

const Instance *selected(const LauncherView &v) {
    return v.selected_instance < v.instances.size() ? &v.instances[v.selected_instance] : nullptr;
}

std::string selected_id(const LauncherView &v) {
    auto p = selected(v);
    return p ? p->id : std::string{};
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

void emit(std::vector<Effect> &out, EffectKind k, const LauncherView &v, unsigned row = 0,
          std::string value = {}) {
    Effect e{k, selected_id(v), v.draft, std::move(value), v.draft.version, row};
    if ((v.page == Page::Versions || v.page == Page::VersionDetails) &&
        v.selected_version < v.versions.size())
        e.version = v.versions[v.selected_version].id;
    out.push_back(std::move(e));
}

void go_home(LauncherView &v, Page tab = Page::Instances) {
    v.page = tab;
    v.focus = FocusZone::Content;
    auto it = std::find(kTabs.begin(), kTabs.end(), tab);
    v.sidebar_cursor = it == kTabs.end() ? 0 : unsigned(it - kTabs.begin());
    if (tab == Page::Instances) {
        v.cursor = v.instances.empty()
                       ? 0
                       : std::min<unsigned>(v.selected_instance, unsigned(v.instances.size() - 1));
    } else {
        v.cursor = 0;
    }
}

void begin_create(LauncherView &v, ControllerState &s, std::vector<Effect> &out) {
    if (v.versions.empty()) {
        v.notice = tr(v.lang, "请先在版本库按 Y 刷新版本目录。",
                      "Refresh the version catalog before creating an instance.");
        return;
    }
    s.return_page = v.page;
    v.page = Page::Create;
    v.cursor = 0;
    std::string version;
    if (v.selected_version < v.versions.size())
        version = v.versions[v.selected_version].id;
    v.draft = Instance{"", "New instance", version, v.default_heap};
    emit(out, EffectKind::BeginCreate, v);
}

void begin_edit(LauncherView &v, ControllerState &s, std::vector<Effect> &out) {
    if (auto p = selected(v)) {
        s.return_page = is_home(v.page) ? v.page : Page::Details;
        v.draft = *p;
        v.page = Page::Edit;
        v.cursor = 0;
        emit(out, EffectKind::BeginEdit, v);
    }
}

void switch_tab(LauncherView &v, int d, std::vector<Effect> &out) {
    auto it = std::find(kTabs.begin(), kTabs.end(), v.page);
    int i = it == kTabs.end() ? int(v.sidebar_cursor % kTabs.size()) : int(it - kTabs.begin());
    i = (i + d + int(kTabs.size())) % int(kTabs.size());
    v.page = kTabs[size_t(i)];
    v.sidebar_cursor = unsigned(i);
    v.focus = FocusZone::Content;
    v.cursor = (v.page == Page::Instances && !v.instances.empty())
                   ? std::min<unsigned>(v.selected_instance, unsigned(v.instances.size() - 1))
                   : 0;
    v.notice.clear();
    if (v.page == Page::Logs)
        emit(out, EffectKind::OpenLog, v, v.log_source);
}

void cycle_theme(LauncherView &v) {
    if (v.theme_mode == ThemeMode::Auto) {
        v.theme_mode = ThemeMode::Dark;
        v.dark = true;
    } else if (v.theme_mode == ThemeMode::Dark) {
        v.theme_mode = ThemeMode::Light;
        v.dark = false;
    } else {
        v.theme_mode = ThemeMode::Auto;
        v.dark = !v.dark;
    }
}

void adjust(LauncherView &v, int d) {
    if (v.page == Page::Settings) {
        if (v.cursor == 0)
            v.lang = (v.lang == Lang::ZhCN) ? Lang::EnUS : Lang::ZhCN;
        else if (v.cursor == 1)
            cycle_theme(v);
        else if (v.cursor == 2)
            v.default_heap = unsigned(std::clamp(int(v.default_heap) + d * 128, 128, 1024));
        return;
    }
    if (v.page != Page::Edit && v.page != Page::Create)
        return;
    if (v.cursor == 2)
        v.draft.heap_mib = unsigned(std::clamp(int(v.draft.heap_mib) + d * 128, 128, 1024));
    if (v.cursor == 1 && !v.versions.empty()) {
        std::vector<unsigned> usable;
        for (unsigned i = 0; i < v.versions.size(); ++i)
            if (v.versions[i].installed || v.versions[i].cached)
                usable.push_back(i);
        if (usable.empty())
            return;
        auto it = std::find_if(usable.begin(), usable.end(),
                               [&](unsigned i) { return v.versions[i].id == v.draft.version; });
        int n = it == usable.end() ? 0 : int(it - usable.begin());
        n = (n + d + int(usable.size())) % int(usable.size());
        v.draft.version = v.versions[usable[size_t(n)]].id;
    }
}

void archive_confirm(LauncherView &v, ControllerState &s, std::vector<Effect> &out, bool yes) {
    s.modal = Modal::None;
    Page back_to = (s.return_page == Page::Details) ? Page::Details : Page::Instances;
    v.page = back_to;
    if (back_to == Page::Details)
        v.cursor = 4;
    else {
        v.focus = FocusZone::Inspector;
        v.inspector_cursor = 4;
    }
    if (yes)
        emit(out, EffectKind::ArchiveInstance, v);
}

void run_inspector_action(LauncherView &v, ControllerState &s, std::vector<Effect> &out,
                          unsigned idx) {
    if (!selected(v))
        return;
    if (idx == 0)
        emit(out, EffectKind::PlayDemo, v, idx);
    else if (idx == 1) {
        s.return_page = Page::Instances;
        emit(out, EffectKind::CheckInstance, v, idx);
    } else if (idx == 2)
        begin_edit(v, s, out);
    else if (idx == 3)
        emit(out, EffectKind::DuplicateInstance, v, idx);
    else if (idx == 4) {
        s.return_page = Page::Instances;
        s.modal = Modal::ArchiveConfirm;
        v.page = Page::ArchiveConfirm;
        v.cursor = 0;
    }
}

void confirm(LauncherView &v, ControllerState &s, std::vector<Effect> &out) {
    if (s.modal == Modal::ArchiveConfirm) {
        archive_confirm(v, s, out, v.cursor == 1);
        return;
    }
    if (is_home(v.page) && v.focus == FocusZone::Sidebar) {
        v.page = kTabs[v.sidebar_cursor % kTabs.size()];
        v.focus = FocusZone::Content;
        v.cursor = 0;
        if (v.page == Page::Logs)
            emit(out, EffectKind::OpenLog, v, v.log_source);
        return;
    }
    switch (v.page) {
    case Page::Instances:
        if (v.instances.empty()) {
            begin_create(v, s, out);
            break;
        }
        if (v.focus == FocusZone::Inspector) {
            run_inspector_action(v, s, out, v.inspector_cursor);
            break;
        }
        v.cursor = std::min<unsigned>(v.cursor, unsigned(v.instances.size() - 1));
        v.selected_instance = v.cursor;
        v.focus = FocusZone::Inspector;
        v.inspector_cursor = 0;
        break;
    case Page::Versions: {
        auto indices = filtered_version_indices(v);
        if (v.cursor >= indices.size())
            break;
        v.selected_version = indices[v.cursor];
        v.page = Page::VersionDetails;
        v.cursor = 0;
        break;
    }
    case Page::VersionDetails:
        if (v.cursor == 0)
            emit(out, EffectKind::InstallVersion, v, v.cursor);
        else if (v.cursor == 1)
            begin_create(v, s, out);
        else if (v.cursor == 2)
            emit(out, EffectKind::VerifyVersion, v, v.cursor);
        break;
    case Page::TestCenter:
        if (v.cursor < v.autotest.steps.size())
            emit(out, EffectKind::RunSingleAutoTest, v, v.cursor,
                 v.autotest.steps[v.cursor].id);
        break;
    case Page::Logs:
        emit(out, EffectKind::ToggleLanServer, v);
        break;
    case Page::Details:
        if (!selected(v))
            break;
        if (v.cursor == 0) {
            s.return_page = Page::Details;
            emit(out, EffectKind::CheckInstance, v, v.cursor);
        } else if (v.cursor == 1)
            begin_edit(v, s, out);
        else if (v.cursor == 2)
            emit(out, EffectKind::DuplicateInstance, v, v.cursor);
        else if (v.cursor == 3)
            emit(out, EffectKind::PlayDemo, v, v.cursor);
        else if (v.cursor == 4) {
            s.return_page = Page::Details;
            s.modal = Modal::ArchiveConfirm;
            v.page = Page::ArchiveConfirm;
            v.cursor = 0;
        } else if (v.cursor == 5)
            go_home(v);
        break;
    case Page::Edit:
    case Page::Create:
        if (v.cursor == 0)
            emit(out, EffectKind::OpenNameKeyboard, v, v.cursor, v.draft.name);
        else if (v.cursor == 1 || v.cursor == 2)
            adjust(v, 1);
        else if (v.cursor >= 3)
            emit(out, v.page == Page::Create ? EffectKind::CreateInstance : EffectKind::SaveInstance,
                 v, v.cursor);
        break;
    case Page::Settings:
        if (v.cursor <= 2)
            adjust(v, 1);
        else if (v.cursor == 3)
            emit(out, EffectKind::OpenRootKeyboard, v, v.cursor, v.shared_root);
        else if (v.cursor == 4)
            emit(out, EffectKind::SavePreferences, v);
        else if (v.cursor == 5)
            emit(out, EffectKind::RefreshLibrary, v);
        else if (v.cursor == 6)
            emit(out, EffectKind::RefreshCatalog, v);
        else if (v.cursor == 7) {
            s.return_page = Page::Settings;
            v.page = Page::Import;
            v.cursor = 0;
        } else if (v.cursor == 8) {
            s.return_page = Page::Settings;
            v.page = Page::Archived;
            v.cursor = 0;
        } else if (v.cursor == 9)
            emit(out, EffectKind::ResetAutoTests, v);
        break;
    case Page::Plan:
        emit(out, EffectKind::ExportPlan, v, v.cursor);
        break;
    case Page::Import:
        if (v.cursor == 0)
            emit(out, EffectKind::OpenRootKeyboard, v, v.cursor, v.shared_root);
        else if (v.cursor == 1)
            emit(out, EffectKind::ImportInstance, v, v.cursor, v.import_path);
        break;
    case Page::Archived:
        if (v.cursor < v.archived_ids.size())
            emit(out, EffectKind::RestoreInstance, v, v.cursor, v.archived_ids[v.cursor]);
        break;
    case Page::ArchiveConfirm:
        archive_confirm(v, s, out, v.cursor == 1);
        break;
    case Page::Transfers:
        if (v.transfer.active) {
            if (s.task_status != TaskStatus::CancellationRequested) {
                s.task_status = TaskStatus::CancellationRequested;
                emit(out, EffectKind::CancelTask, v);
            }
        } else {
            go_home(v, is_home(s.return_page) ? s.return_page : Page::Versions);
        }
        break;
    }
}

} // namespace

std::vector<Effect> transition(LauncherView &v, ControllerState &s, Input in, int row) {
    std::vector<Effect> out;
    if (in == Input::TaskStarted) {
        s.task_status = TaskStatus::Running;
        return out;
    }
    if (in == Input::TaskFinished) {
        s.task_status = TaskStatus::Idle;
        return out;
    }
    if (in == Input::Close) {
        if (v.transfer.active) {
            if (s.task_status != TaskStatus::CancellationRequested) {
                s.task_status = TaskStatus::CancellationRequested;
                emit(out, EffectKind::CancelTask, v);
            }
        } else {
            emit(out, EffectKind::Close, v);
        }
        return out;
    }
    if (in == Input::CancelTask) {
        if (s.task_status == TaskStatus::Running) {
            s.task_status = TaskStatus::CancellationRequested;
            emit(out, EffectKind::CancelTask, v);
        }
        return out;
    }
    if (s.modal == Modal::ArchiveConfirm || v.page == Page::ArchiveConfirm) {
        if (in == Input::Back)
            archive_confirm(v, s, out, false);
        else if (in == Input::Confirm)
            archive_confirm(v, s, out, v.cursor == 1);
        else if (in == Input::Left || in == Input::Right || in == Input::Up || in == Input::Down)
            v.cursor = v.cursor == 0 ? 1 : 0;
        else if (in == Input::FocusRow && row >= 0 && row < 2)
            v.cursor = unsigned(row);
        return out;
    }

    switch (in) {
    case Input::FocusRow:
        if (v.page == Page::Instances) {
            if (row >= 0 && unsigned(row) < v.instances.size()) {
                v.focus = FocusZone::Content;
                v.cursor = unsigned(row);
                v.selected_instance = unsigned(row);
            }
        } else {
            unsigned n = launcher_row_count(v);
            if (row >= 0 && unsigned(row) < n) {
                v.focus = FocusZone::Content;
                v.cursor = unsigned(row);
            }
        }
        break;
    case Input::InspectorAction:
        if (v.page == Page::Instances && !v.instances.empty() && row >= 0 && row < 5) {
            v.focus = FocusZone::Inspector;
            v.inspector_cursor = unsigned(row);
            v.selected_instance = std::min<unsigned>(v.cursor, unsigned(v.instances.size() - 1));
            run_inspector_action(v, s, out, v.inspector_cursor);
        }
        break;
    case Input::PlayDemo:
        if (!v.instances.empty()) {
            v.selected_instance = std::min<unsigned>(
                v.cursor < v.instances.size() ? v.cursor : v.selected_instance,
                unsigned(v.instances.size() - 1));
            emit(out, EffectKind::PlayDemo, v);
        }
        break;
    case Input::RunAllTests:
        emit(out, EffectKind::RunAllAutoTests, v);
        break;
    case Input::RunSingleTest:
        if (row >= 0 && size_t(row) < v.autotest.steps.size()) {
            v.cursor = unsigned(row);
            emit(out, EffectKind::RunSingleAutoTest, v, unsigned(row),
                 v.autotest.steps[size_t(row)].id);
        }
        break;
    case Input::ResumeTests:
        emit(out, EffectKind::ResumeAutoTests, v);
        break;
    case Input::ResetTests:
        emit(out, EffectKind::ResetAutoTests, v);
        break;
    case Input::ToggleLanServer:
        emit(out, EffectKind::ToggleLanServer, v);
        break;
    case Input::SelectLogSource:
        if (row >= 0 && row < 6) {
            v.log_source = unsigned(row);
            v.log_scroll = 0;
            emit(out, EffectKind::OpenLog, v, v.log_source);
        }
        break;
    case Input::SetVersionFilter:
        if (row >= 0 && row <= 2) {
            v.version_filter = row;
            v.cursor = 0;
        }
        break;
    case Input::LogScrollDelta:
        if (v.page == Page::Logs) {
            unsigned max_scroll = v.log.size() > 12 ? unsigned(v.log.size() - 12) : 0;
            v.log_scroll = unsigned(std::clamp<int>(int(v.log_scroll) + row, 0, int(max_scroll)));
        } else if (v.page == Page::Plan) {
            unsigned n = launcher_row_count(v);
            unsigned max_scroll = n > 14 ? n - 14 : 0;
            v.plan_scroll = unsigned(std::clamp<int>(int(v.plan_scroll) + row, 0, int(max_scroll)));
        }
        break;
    case Input::OpenTransfers:
        s.return_page = is_home(v.page) ? v.page : Page::Versions;
        v.page = Page::Transfers;
        v.cursor = 0;
        break;
    case Input::Up:
    case Input::Down:
        if (is_home(v.page) && v.focus == FocusZone::Sidebar) {
            v.sidebar_cursor = (v.sidebar_cursor + (in == Input::Down ? 1u : 4u)) % 5u;
            v.page = kTabs[v.sidebar_cursor];
            v.cursor = 0;
            if (v.page == Page::Logs)
                emit(out, EffectKind::OpenLog, v, v.log_source);
            break;
        }
        if (v.page == Page::Instances && v.focus == FocusZone::Inspector) {
            v.inspector_cursor = (v.inspector_cursor + (in == Input::Down ? 1u : 4u)) % 5u;
            break;
        }
        if (v.page == Page::Logs) {
            unsigned max_scroll = v.log.size() > 13 ? unsigned(v.log.size() - 13) : 0;
            if (in == Input::Down && v.log_scroll < max_scroll)
                ++v.log_scroll;
            else if (in == Input::Up && v.log_scroll > 0)
                --v.log_scroll;
            break;
        }
        if (v.page == Page::Plan) {
            unsigned n = launcher_row_count(v);
            unsigned max_scroll = n > 14 ? n - 14 : 0;
            if (in == Input::Down && v.plan_scroll < max_scroll)
                ++v.plan_scroll;
            else if (in == Input::Up && v.plan_scroll > 0)
                --v.plan_scroll;
            break;
        }
        {
            unsigned n = launcher_row_count(v);
            if (!n)
                break;
            if (v.page == Page::Instances) {
                unsigned total_rows = (n + 1u) / 2u;
                unsigned cur_row = v.cursor / 2u;
                if (in == Input::Down) {
                    if (cur_row + 1u < total_rows)
                        v.cursor = std::min<unsigned>(n - 1u, v.cursor + 2u);
                } else if (v.cursor >= 2u) {
                    v.cursor -= 2u;
                }
                v.selected_instance = v.cursor;
            } else if (v.page == Page::Versions || v.page == Page::TestCenter ||
                       v.page == Page::Settings || v.page == Page::Archived) {
                if (in == Input::Down)
                    v.cursor = std::min<unsigned>(v.cursor + 1u, n - 1u);
                else if (v.cursor > 0)
                    --v.cursor;
            } else if (in == Input::Down) {
                v.cursor = (v.cursor + 1u) % n;
            } else {
                v.cursor = (v.cursor + n - 1u) % n;
            }
        }
        break;
    case Input::Left:
    case Input::Right:
        if (is_home(v.page) && v.focus == FocusZone::Sidebar) {
            if (in == Input::Right)
                v.focus = FocusZone::Content;
            break;
        }
        if (v.page == Page::Instances) {
            if (v.focus == FocusZone::Inspector) {
                if (in == Input::Left)
                    v.focus = FocusZone::Content;
            } else if (in == Input::Right) {
                if ((v.cursor % 2u == 0u) && (v.cursor + 1u < v.instances.size())) {
                    ++v.cursor;
                    v.selected_instance = v.cursor;
                } else if (!v.instances.empty()) {
                    v.selected_instance = std::min<unsigned>(v.cursor, unsigned(v.instances.size() - 1));
                    v.focus = FocusZone::Inspector;
                    v.inspector_cursor = 0;
                }
            } else {
                if (v.cursor % 2u == 1u) {
                    --v.cursor;
                    v.selected_instance = v.cursor;
                } else {
                    v.focus = FocusZone::Sidebar;
                    v.sidebar_cursor = 0;
                }
            }
        } else if (v.page == Page::Settings) {
            if (v.cursor <= 2) {
                adjust(v, in == Input::Right ? 1 : -1);
            } else if (in == Input::Left) {
                v.focus = FocusZone::Sidebar;
                v.sidebar_cursor = 4;
            }
        } else if (v.page == Page::Logs) {
            int next_src = std::clamp(int(v.log_source) + (in == Input::Right ? 1 : -1), 0, 5);
            if (in == Input::Left && v.log_source == 0) {
                v.focus = FocusZone::Sidebar;
                v.sidebar_cursor = 3;
            } else if (unsigned(next_src) != v.log_source) {
                v.log_source = unsigned(next_src);
                v.log_scroll = 0;
                emit(out, EffectKind::OpenLog, v, v.log_source);
            }
        } else if (is_home(v.page)) {
            if (in == Input::Left) {
                v.focus = FocusZone::Sidebar;
                auto it = std::find(kTabs.begin(), kTabs.end(), v.page);
                v.sidebar_cursor = it == kTabs.end() ? 0 : unsigned(it - kTabs.begin());
            }
        } else if (v.page == Page::Edit || v.page == Page::Create) {
            adjust(v, in == Input::Right ? 1 : -1);
        }
        break;
    case Input::NextTab:
        switch_tab(v, 1, out);
        break;
    case Input::PreviousTab:
        switch_tab(v, -1, out);
        break;
    case Input::Back:
        if (v.page == Page::Instances && v.focus == FocusZone::Inspector) {
            v.focus = FocusZone::Content;
        } else if (v.page == Page::Details) {
            go_home(v);
        } else if (v.page == Page::Edit) {
            v.draft = Instance{};
            if (s.return_page == Page::Details) {
                v.page = Page::Details;
                v.cursor = 1;
            } else {
                go_home(v, Page::Instances);
                v.focus = FocusZone::Inspector;
                v.inspector_cursor = 2;
            }
        } else if (v.page == Page::Create) {
            v.page = s.return_page;
            v.focus = FocusZone::Content;
            v.cursor = 0;
            v.draft = Instance{};
        } else if (v.page == Page::VersionDetails) {
            v.page = Page::Versions;
            v.focus = FocusZone::Content;
            v.cursor = 0;
            auto indices = filtered_version_indices(v);
            for (unsigned i = 0; i < indices.size(); ++i)
                if (indices[i] == v.selected_version)
                    v.cursor = i;
        } else if (v.page == Page::Transfers) {
            if (v.transfer.active) {
                if (s.task_status != TaskStatus::CancellationRequested) {
                    s.task_status = TaskStatus::CancellationRequested;
                    emit(out, EffectKind::CancelTask, v);
                }
            } else {
                go_home(v, is_home(s.return_page) ? s.return_page : Page::Versions);
            }
        } else if (v.page == Page::Archived || v.page == Page::Import) {
            v.page = Page::Settings;
            v.sidebar_cursor = 4;
            v.focus = FocusZone::Content;
            v.cursor = 0;
        } else if (v.page == Page::Plan) {
            v.plan_scroll = 0;
            if (s.return_page == Page::Details) {
                v.page = Page::Details;
                v.cursor = 0;
            } else {
                go_home(v, Page::Instances);
                v.focus = FocusZone::Inspector;
                v.inspector_cursor = 1;
            }
        } else if (is_home(v.page) && v.focus == FocusZone::Content) {
            v.focus = FocusZone::Sidebar;
        } else {
            go_home(v);
        }
        v.notice.clear();
        break;
    case Input::NewInstance:
        if (v.page == Page::Versions) {
            auto indices = filtered_version_indices(v);
            if (v.cursor < indices.size())
                v.selected_version = indices[v.cursor];
        }
        begin_create(v, s, out);
        break;
    case Input::EditInstance:
        begin_edit(v, s, out);
        break;
    case Input::Archive:
        if (selected(v)) {
            s.return_page = is_home(v.page) ? v.page : Page::Details;
            s.modal = Modal::ArchiveConfirm;
            v.page = Page::ArchiveConfirm;
            v.cursor = 0;
        }
        break;
    case Input::Restore:
        if (v.cursor < v.archived_ids.size())
            emit(out, EffectKind::RestoreInstance, v, v.cursor, v.archived_ids[v.cursor]);
        break;
    case Input::Refresh:
        if (v.page == Page::Versions)
            emit(out, EffectKind::RefreshCatalog, v);
        else if (v.page == Page::TestCenter)
            emit(out, EffectKind::ResumeAutoTests, v);
        else if (v.page == Page::Logs)
            emit(out, EffectKind::ToggleLanServer, v);
        else
            emit(out, EffectKind::RefreshLibrary, v);
        break;
    case Input::ImportMetadata:
        emit(out, EffectKind::RefreshCatalog, v);
        break;
    case Input::Duplicate:
        emit(out, EffectKind::DuplicateInstance, v);
        break;
    case Input::Confirm:
        confirm(v, s, out);
        break;
    case Input::CancelTask:
    case Input::TaskStarted:
    case Input::TaskFinished:
    case Input::Close:
        break;
    }
    return out;
}

} // namespace sc::ui
