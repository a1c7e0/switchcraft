#include "launcher_controller.hpp"
#include <cassert>
#include <string>
#include <vector>

using namespace sc::ui;

static bool has(const std::vector<Effect> &effects, EffectKind kind) {
    for (const auto &e : effects) {
        if (e.kind == kind)
            return true;
    }
    return false;
}

int main() {
    LauncherView v;
    ControllerState state;
    v.instances = {{"a", "Alpha", "v1", 512}, {"b", "Beta", "v2", 768}};
    v.versions = {{"v1", "release", true, true}};

    // 1. 2D Focus navigation on Instances: Content <-> Inspector <-> Edit <-> Cancel.
    v.cursor = 1;
    auto effects = transition(v, state, Input::Confirm); // focuses Inspector on card 1
    assert(effects.empty() && v.page == Page::Instances &&
           v.focus == FocusZone::Inspector && v.selected_instance == 1);

    LauncherView empty;
    ControllerState empty_state;
    effects = transition(empty, empty_state, Input::NewInstance);
    assert(effects.empty() && empty.page == Page::Instances && !empty.notice.empty());

    effects = transition(v, state, Input::EditInstance);
    assert(has(effects, EffectKind::BeginEdit) && v.page == Page::Edit);
    v.draft.name = "Unsaved change";
    effects = transition(v, state, Input::Back);
    assert(effects.empty() && v.page == Page::Instances &&
           v.focus == FocusZone::Inspector && v.inspector_cursor == 2 && v.draft.id.empty());
    effects = transition(v, state, Input::Back); // Inspector -> Content
    assert(effects.empty() && v.page == Page::Instances && v.focus == FocusZone::Content);

    // 2. Creating a profile only opens a draft; Back cancels it.
    effects = transition(v, state, Input::NewInstance);
    assert(v.page == Page::Create && has(effects, EffectKind::BeginCreate));
    effects = transition(v, state, Input::Back);
    assert(effects.empty() && v.page == Page::Instances);
    effects = transition(v, state, Input::NewInstance);
    v.cursor = 3;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::CreateInstance));

    // 3. Archive confirmation modal from Inspector & Details.
    v.page = Page::Details;
    v.cursor = 0;
    v.selected_instance = 1;
    effects = transition(v, state, Input::Archive);
    assert(effects.empty() && state.modal == Modal::ArchiveConfirm);
    effects = transition(v, state, Input::Back);
    assert(effects.empty() && state.modal == Modal::None);
    effects = transition(v, state, Input::Archive);
    effects = transition(v, state, Input::Confirm);
    assert(effects.empty() && state.modal == Modal::None);
    effects = transition(v, state, Input::Archive);
    transition(v, state, Input::Right);
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::ArchiveInstance) && state.modal == Modal::None);

    // 4. Task cancellation changes reducer state once and emits one request.
    transition(v, state, Input::TaskStarted);
    effects = transition(v, state, Input::CancelTask);
    assert(has(effects, EffectKind::CancelTask));
    assert(state.task_status == TaskStatus::CancellationRequested);
    effects = transition(v, state, Input::CancelTask);
    assert(effects.empty());
    transition(v, state, Input::TaskFinished);
    assert(state.task_status == TaskStatus::Idle);

    // 5. Version catalog & filtering.
    v.page = Page::Versions;
    v.versions = {{"v-new", "release", false, false}, {"26.4-snapshot-6", "snapshot", true, true}};
    v.cursor = 0;
    effects = transition(v, state, Input::SetVersionFilter, 1); // Snapshot filter
    assert(v.version_filter == 1 && v.cursor == 0);
    effects = transition(v, state, Input::SetVersionFilter, 0); // All
    effects = transition(v, state, Input::Confirm);
    assert(effects.empty() && v.page == Page::VersionDetails && v.selected_version == 0);
    v.cursor = 0;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::InstallVersion) && effects[0].version == "v-new");
    v.cursor = 1;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::BeginCreate) && v.page == Page::Create && v.draft.version == "v-new");
    transition(v, state, Input::Back);
    assert(v.page == Page::VersionDetails);
    transition(v, state, Input::Back);
    assert(v.page == Page::Versions && v.cursor == 0);

    // 6. Inspector action direct dispatch & Details compatibility.
    v.page = Page::Instances;
    v.selected_instance = 0;
    v.cursor = 0;
    effects = transition(v, state, Input::InspectorAction, 0);
    assert(has(effects, EffectKind::PlayDemo) && effects[0].instance_id == "a");
    v.page = Page::Details;
    v.cursor = 3;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::PlayDemo) && effects[0].instance_id == "a");

    // 7. Settings bilingual language, theme, heap & updated row indices (0..9).
    v.page = Page::Settings;
    v.focus = FocusZone::Content;
    v.cursor = 0;
    assert(v.lang == Lang::ZhCN);
    transition(v, state, Input::Right);
    assert(v.lang == Lang::EnUS);
    transition(v, state, Input::Left);
    assert(v.lang == Lang::ZhCN);
    v.cursor = 4;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::SavePreferences));
    effects = transition(v, state, Input::Refresh);
    assert(has(effects, EffectKind::RefreshLibrary));
    v.page = Page::Versions;
    effects = transition(v, state, Input::Refresh);
    assert(has(effects, EffectKind::RefreshCatalog));
    v.page = Page::Settings;
    v.cursor = 6;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::RefreshCatalog));
    v.cursor = 7;
    effects = transition(v, state, Input::Confirm);
    assert(v.page == Page::Import && effects.empty());
    v.import_path = "/sdmc/source";
    v.cursor = 0;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::OpenRootKeyboard));
    v.cursor = 1;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::ImportInstance) && effects[0].value == "/sdmc/source");
    transition(v, state, Input::Back);
    assert(v.page == Page::Settings);
    v.cursor = 8;
    effects = transition(v, state, Input::Confirm);
    assert(v.page == Page::Archived);
    v.archived_ids = {"arch-1"};
    v.cursor = 0;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::RestoreInstance) && effects[0].value == "arch-1");
    transition(v, state, Input::Back);
    v.page = Page::Settings;
    v.cursor = 9;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::ResetAutoTests));

    // 8. TestCenter & Logs effects.
    v.page = Page::TestCenter;
    v.focus = FocusZone::Content;
    v.autotest = sc::autotest_load("/nonexistent-ctrl-test");
    v.cursor = 2;
    effects = transition(v, state, Input::Confirm);
    assert(has(effects, EffectKind::RunSingleAutoTest) && effects[0].value == "vulkan-offscreen");
    effects = transition(v, state, Input::RunAllTests);
    assert(has(effects, EffectKind::RunAllAutoTests));
    effects = transition(v, state, Input::ResumeTests);
    assert(has(effects, EffectKind::ResumeAutoTests));
    effects = transition(v, state, Input::ResetTests);
    assert(has(effects, EffectKind::ResetAutoTests));

    v.page = Page::Logs;
    v.focus = FocusZone::Content;
    effects = transition(v, state, Input::ToggleLanServer);
    assert(has(effects, EffectKind::ToggleLanServer));
    effects = transition(v, state, Input::SelectLogSource, 3);
    assert(has(effects, EffectKind::OpenLog) && effects[0].row == 3 && v.log_source == 3);

    // 9. Transfer cancellation + close gating.
    v.page = Page::Versions;
    transition(v, state, Input::OpenTransfers);
    assert(v.page == Page::Transfers);
    v.transfer.active = true;
    transition(v, state, Input::TaskStarted);
    effects = transition(v, state, Input::Back);
    assert(has(effects, EffectKind::CancelTask) && v.page == Page::Transfers);
    effects = transition(v, state, Input::Close);
    assert(effects.empty());
    v.transfer.active = false;
    transition(v, state, Input::TaskFinished);
    transition(v, state, Input::Back);
    assert(v.page == Page::Versions);
    effects = transition(v, state, Input::Close);
    assert(has(effects, EffectKind::Close));

    // 10. 2-column scrollable grid + 2D Sidebar/Content/Inspector focus traversal for 8 instances.
    v.page = Page::Instances;
    v.focus = FocusZone::Content;
    v.instances.resize(8);
    v.cursor = 0;
    transition(v, state, Input::Down); // row 0 -> row 1 col 0 (2)
    assert(v.cursor == 2);
    transition(v, state, Input::Down); // -> 4
    assert(v.cursor == 4);
    transition(v, state, Input::Down); // -> 6
    assert(v.cursor == 6);
    transition(v, state, Input::Right); // col 0 -> col 1 (7)
    assert(v.cursor == 7 && v.selected_instance == 7);
    transition(v, state, Input::Right); // col 1 -> Inspector!
    assert(v.focus == FocusZone::Inspector && v.selected_instance == 7);
    transition(v, state, Input::Left); // Inspector -> Content (7)
    assert(v.focus == FocusZone::Content && v.cursor == 7);
    transition(v, state, Input::Left); // col 1 -> col 0 (6)
    assert(v.focus == FocusZone::Content && v.cursor == 6);
    transition(v, state, Input::Left); // col 0 -> Sidebar!
    assert(v.focus == FocusZone::Sidebar);
    transition(v, state, Input::Right); // Sidebar -> Content!
    assert(v.focus == FocusZone::Content);

    return 0;
}
