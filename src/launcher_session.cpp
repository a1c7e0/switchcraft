#include "launcher_session.hpp"
#include "prism_metadata.hpp"
#include "switchcraft/minecraft_launch.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>

namespace sc::ui {
namespace {

bool exists(const std::string &p) {
    std::ifstream f(p, std::ios::binary);
    return bool(f);
}

std::string derive_sd_root(const std::string &runtime_root, const std::string &override_sd) {
    if (!override_sd.empty())
        return override_sd;
    if (runtime_root.rfind("sdmc:/", 0) == 0)
        return "sdmc:";
    std::filesystem::path p(runtime_root);
    if (p.has_parent_path() && p.parent_path().has_parent_path())
        return p.parent_path().parent_path().string();
    return ".";
}

std::string find_latest_vm_log(const std::string &logs_dir, const std::string &suffix) {
    std::error_code ec;
    std::filesystem::path best;
    uint64_t best_tick = 0;
    for (const auto &entry : std::filesystem::directory_iterator(logs_dir, ec)) {
        if (!entry.is_regular_file(ec))
            continue;
        std::string name = entry.path().filename().string();
        if (name.rfind("switchcraft-java25-vm-", 0) == 0 &&
            name.size() > 22 + suffix.size() &&
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            std::string num = name.substr(22, name.size() - 22 - suffix.size());
            uint64_t val = 0;
            bool ok = !num.empty();
            for (unsigned char c : num) {
                if (!std::isdigit(c)) {
                    ok = false;
                    break;
                }
                val = val * 10 + (c - '0');
            }
            if (ok && val >= best_tick) {
                best_tick = val;
                best = entry.path();
            }
        }
    }
    return best.empty() ? std::string{} : best.string();
}

} // namespace

LauncherSession::LauncherSession(std::string root, LauncherServices s)
    : root_(std::move(root)),
      sd_root_(derive_sd_root(root_, s.sd_root)),
      logs_(root_ + "/logs"),
      services_(std::move(s)) {
    if (!services_.keyboard)
        services_.keyboard = [](const auto &, const auto &i, unsigned) { return i; };
    if (!services_.log)
        services_.log = [](const auto &) {};
}

LauncherSession::~LauncherSession() {
    lan_server.stop();
    job.cancel();
}

void LauncherSession::log(const std::string &s) { services_.log(s); }

void LauncherSession::initialize() {
    load_preferences();
    if (exists(root_ + "/config/launcher.json"))
        try {
            ca_bundle = read_json(root_ + "/config/launcher.json")
                            .value("network_ca_file", std::string{});
        } catch (...) {
        }
    view.autotest = autotest_reconcile_crashed(root_);
    refresh();
    load_log_source(view.log_source);
}

void LauncherSession::load_preferences() {
    try {
        config = load_config(root_ + "/config/launcher.json");
    } catch (const std::exception &e) {
        config_valid = false;
        view.notice = tr(view.lang, "现有配置文件无法读取，已保留原文件。",
                         "Existing configuration could not be read; preserved.");
        log(std::string("Configuration: ") + e.what());
    }
    view.shared_root = config.root;
    view.default_heap = std::max(128u, config.heap_mib);
    config.graphics = "nvk";
    config.runtime = "openjdk25";
    view.dark = services_.system_dark;
    view.lang = services_.system_zh ? Lang::ZhCN : Lang::EnUS;
    view.theme_mode = ThemeMode::Auto;

    if (exists(root_ + "/config/launcher-ui.json"))
        try {
            auto ui = read_json(root_ + "/config/launcher-ui.json");
            if (ui.contains("dark") && ui["dark"].is_boolean())
                view.dark = ui["dark"].get<bool>();
            int tm = ui.value("theme_mode", int(ThemeMode::Auto));
            if (tm >= 0 && tm <= 2) {
                view.theme_mode = ThemeMode(tm);
                if (view.theme_mode == ThemeMode::Dark)
                    view.dark = true;
                else if (view.theme_mode == ThemeMode::Light)
                    view.dark = false;
                else
                    view.dark = services_.system_dark;
            }
            if (ui.contains("lang") && ui["lang"].is_string()) {
                std::string l = ui["lang"].get<std::string>();
                if (l == "en-US")
                    view.lang = Lang::EnUS;
                else if (l == "zh-CN")
                    view.lang = Lang::ZhCN;
            }
        } catch (const std::exception &e) {
            config_valid = false;
            log(std::string("UI configuration preserved: ") + e.what());
        }
}

void LauncherSession::refresh() {
    std::vector<std::string> errors;
    view.instances = scan_instances(root_, &errors);
    std::string selected = view.selected_version < view.versions.size()
                               ? view.versions[view.selected_version].id
                               : kPinnedMinecraftVersion;
    auto installed = [&](const std::string &id) {
        try {
            auto p = install_receipt_path(view.shared_root, id);
            if (exists(p)) {
                auto j = read_json(p);
                return j.value("installed", false) && j.value("version", std::string{}) == id;
            }
        } catch (...) {
        }
        return false;
    };
    view.versions.clear();
    std::set<std::string> seen;
    for (const auto &id : scan_versions(view.shared_root)) {
        seen.insert(id);
        view.versions.push_back({id, "local", installed(id), true});
    }
    if (exists(view.shared_root + "/meta/net.minecraft/index.json"))
        try {
            for (const auto &e : load_prism_versions(view.shared_root, "net.minecraft"))
                if (!seen.count(e.version)) {
                    seen.insert(e.version);
                    view.versions.push_back(
                        {e.version, e.type, installed(e.version),
                         exists(view.shared_root + "/meta/net.minecraft/" + e.version + ".json")});
                }
        } catch (const std::exception &e) {
            errors.push_back(e.what());
        }
    if (!seen.count(kPinnedMinecraftVersion))
        view.versions.insert(view.versions.begin(),
                             {kPinnedMinecraftVersion, "snapshot",
                              installed(kPinnedMinecraftVersion), false});
    view.selected_version = 0;
    for (unsigned i = 0; i < view.versions.size(); i++)
        if (view.versions[i].id == selected)
            view.selected_version = i;

    view.archived_ids.clear();
    view.archived_names.clear();
    try {
        for (const auto &a : list_archived_instances(root_)) {
            view.archived_ids.push_back(a.archive_id);
            view.archived_names.push_back(a.name + " / " + a.version);
        }
    } catch (const std::exception &e) {
        errors.push_back(e.what());
    }
    if (!errors.empty()) {
        view.notice = tr(view.lang, "部分配置无法读取，请查看日志。",
                         "Some profiles could not be read. See the launcher log.");
        for (const auto &e : errors)
            log("Library scan: " + e);
    }
    if (view.instances.empty()) {
        view.cursor = 0;
        view.selected_instance = 0;
    } else {
        if (view.selected_instance >= view.instances.size())
            view.selected_instance = 0;
        if (view.page == Page::Instances && view.cursor >= view.instances.size())
            view.cursor = unsigned(view.instances.size() - 1);
    }
    view.autotest = autotest_load(root_);
    view.lan = lan_server.status();
}

void LauncherSession::save_preferences() {
    if (!config_valid)
        throw std::runtime_error("Repair the existing configuration on SD before saving.");
    config.root = view.shared_root;
    config.heap_mib = view.default_heap;
    save_config(root_ + "/config/launcher.json", config);
    Json ui = Json::object();
    if (exists(root_ + "/config/launcher-ui.json"))
        try {
            ui = read_json(root_ + "/config/launcher-ui.json");
        } catch (...) {
        }
    ui["schema_version"] = 1;
    ui["dark"] = view.dark;
    ui["theme_mode"] = int(view.theme_mode);
    ui["lang"] = (view.lang == Lang::ZhCN) ? "zh-CN" : "en-US";
    save_json_atomic(root_ + "/config/launcher-ui.json", ui);
    view.notice = tr(view.lang, "偏好设置已保存。", "Preferences saved.");
    log("Launcher preferences saved");
}

void LauncherSession::load_log_source(unsigned source_idx) {
    view.log.clear();
    std::string target;
    switch (source_idx) {
    case 0:
        target = logs_ + "/minecraft-launcher.log";
        break;
    case 1:
        target = logs_ + "/autotest-state.json";
        break;
    case 2:
        target = logs_ + "/switchcraft-java25.log";
        break;
    case 3:
        target = logs_ + "/switch-diagnostics.log";
        break;
    case 4:
        target = find_latest_vm_log(logs_, "-stdout.log");
        break;
    case 5:
        target = find_latest_vm_log(logs_, "-stderr.log");
        break;
    default:
        break;
    }
    if (target.empty()) {
        view.log_scroll = 0;
        return;
    }
    std::ifstream in(target);
    if (!in) {
        view.log_scroll = 0;
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        view.log.push_back(line);
        if (view.log.size() > 500)
            view.log.erase(view.log.begin());
    }
    view.log_scroll = view.log.size() > 12 ? unsigned(view.log.size() - 12) : 0;
}

void LauncherSession::start_task(const std::string &t, LauncherJob::Work w, bool network) {
    if (network && !network_ready) {
        if (services_.network_begin)
            services_.network_begin();
        network_ready = true;
    }
    job.start(t, [work = std::move(w)](const DownloadCallbacks &cb) {
        struct TransportGuard {
            ~TransportGuard() { cleanup_thread_download_transport(); }
        } guard;
        return work(cb);
    });
    task_seen_ = false;
    last_progress_.clear();
    view.transfer = TransferView{};
    view.transfer.title = t;
    view.transfer.active = true;
    controller.return_page = view.page;
    view.page = Page::Transfers;
    view.cursor = 0;
    transition(view, controller, Input::TaskStarted);
    log("Task started: " + t);
}

InstallOptions LauncherSession::options() const {
    InstallOptions o;
    o.ca_bundle = ca_bundle;
    o.repair_corrupt_managed_cache = true;
    return o;
}

void LauncherSession::check_instance(const std::string &id) {
    auto i = load_instance(root_, id);
    view.plan = make_instance_plan(i, view.shared_root, root_);
    view.page = Page::Plan;
    view.plan_scroll = 0;
    view.cursor = 0;
}

void LauncherSession::handle(const Effect &e) {
    std::string root = view.shared_root;
    switch (e.kind) {
    case EffectKind::BeginCreate:
    case EffectKind::BeginEdit:
        break;
    case EffectKind::OpenNameKeyboard:
        view.draft.name = services_.keyboard(
            tr(view.lang, "输入实例名称", "Instance name"), view.draft.name, 24);
        break;
    case EffectKind::OpenRootKeyboard:
        if (view.page == Page::Import) {
            view.import_path = services_.keyboard(
                tr(view.lang, "Prism 实例文件夹路径", "Prism instance folder"), view.import_path, 240);
        } else {
            auto p = services_.keyboard(
                tr(view.lang, "共享 Minecraft 根目录", "Shared Minecraft installation"),
                view.shared_root, 240);
            if (p.empty() || p.find("..") != p.npos || p.find_first_of("\r\n\t") != p.npos)
                throw std::runtime_error("Invalid installation folder");
            view.shared_root = p;
            refresh();
            view.notice = tr(view.lang, "目录已变更，请保存偏好设置以持久化。",
                             "Folder changed. Save preferences to keep it.");
        }
        break;
    case EffectKind::SavePreferences:
        save_preferences();
        break;
    case EffectKind::RefreshLibrary:
        refresh();
        view.notice = tr(view.lang, "本地实例与版本库已刷新。", "Local library refreshed.");
        break;
    case EffectKind::RefreshCatalog: {
        auto o = options();
        start_task(
            tr(view.lang, "刷新官方版本目录", "Refresh versions"),
            [root, o](const auto &c) {
                return refresh_catalog(root, kPinnedMinecraftVersion, o, c).to_json();
            },
            true);
        break;
    }
    case EffectKind::InstallVersion: {
        auto o = options();
        auto v = e.version;
        start_task(
            std::string(tr(view.lang, "下载/修复 ", "Install / repair ")) + v,
            [root, v, o](const auto &c) { return prepare_install(root, v, o, c).to_json(); },
            true);
        break;
    }
    case EffectKind::VerifyVersion: {
        auto o = options();
        auto v = e.version;
        start_task(
            std::string(tr(view.lang, "校验 ", "Verify ")) + v,
            [root, v, o](const auto &c) { return verify_install(root, v, o, c).to_json(); },
            false);
        break;
    }
    case EffectKind::CreateInstance:
    case EffectKind::SaveInstance: {
        auto d = e.draft;
        auto o = options();
        bool create = e.kind == EffectKind::CreateInstance;
        auto runtime = root_;
        bool prism = exists(root + "/meta/net.minecraft/" + d.version + ".json") ||
                     !exists(root + "/versions/" + d.version + "/" + d.version + ".json");
        start_task(
            create ? tr(view.lang, "创建实例", "Create instance")
                   : tr(view.lang, "更新实例", "Update instance"),
            [root, runtime, d, o, create, prism](const auto &c) {
                bool need = create || load_instance(runtime, d.id).version != d.version;
                if (prism && need) {
                    auto r = verify_install(root, d.version, o, c);
                    if (r.cancelled)
                        return r.to_json();
                    if (!r.ok) {
                        r = prepare_install(root, d.version, o, c);
                        if (!r.ok)
                            return r.to_json();
                    }
                }
                if (c.cancelled && c.cancelled())
                    throw std::runtime_error("Cancelled before updating profile");
                Instance i = d;
                if (create)
                    i = create_instance(runtime, root, d.name, d.version, d.heap_mib);
                else {
                    auto old = load_instance(runtime, d.id);
                    if (old.version != d.version)
                        update_instance_version(runtime, root, d.id, d.version);
                    save_instance(runtime, d);
                }
                return Json{{"ok", true}, {"status", "profile_saved"}, {"instance_id", i.id}};
            },
            prism);
        break;
    }
    case EffectKind::CheckInstance:
        check_instance(e.instance_id);
        break;
    case EffectKind::PlayDemo: {
        const std::string runtime = root_;
        const std::string shared = view.shared_root;
        const std::string id = e.instance_id;
        start_task(
            tr(view.lang, "准备 26.4-snapshot-6 Demo 启动", "Prepare 26.4-snapshot-6 Demo"),
            [runtime, shared, id](const DownloadCallbacks &callbacks) {
                auto progress = [](void *context, unsigned long long bytes,
                                   unsigned long long total, const char *message) {
                    const auto *task = static_cast<const DownloadCallbacks *>(context);
                    if (task->cancelled && task->cancelled())
                        return 0;
                    if (!task->progress)
                        return 1;
                    return task->progress({static_cast<uint64_t>(bytes), static_cast<uint64_t>(total),
                                           message ? message : "Verifying snapshot"})
                               ? 1
                               : 0;
                };
                char error[512]{};
                if (!sc_minecraft_launch_prepare(runtime.c_str(), shared.c_str(), id.c_str(),
                                                 progress, const_cast<DownloadCallbacks *>(&callbacks),
                                                 error, sizeof(error)))
                    return Json{
                        {"ok", false}, {"status", "launch_blocked"}, {"details", {{"error", error}}}};
                return Json{{"ok", true}, {"status", "launch_queued"}, {"instance_id", id}};
            },
            false);
        break;
    }
    case EffectKind::DuplicateInstance: {
        auto i = load_instance(root_, e.instance_id);
        duplicate_instance(root_, root, i.id, i.name + " copy");
        refresh();
        view.page = Page::Instances;
        view.focus = FocusZone::Content;
        view.notice = tr(view.lang, "已克隆实例配置（未复制存档）。",
                         "Duplicated settings; saves were not copied.");
        break;
    }
    case EffectKind::ArchiveInstance:
        archive_instance(root_, e.instance_id);
        refresh();
        view.page = Page::Instances;
        view.focus = FocusZone::Content;
        view.notice = tr(view.lang, "实例已归档，可在设置中随时恢复。",
                         "Instance archived. Restore it from Settings.");
        break;
    case EffectKind::RestoreInstance: {
        auto i = restore_instance(root_, e.value);
        refresh();
        view.page = Page::Instances;
        view.focus = FocusZone::Content;
        view.notice = trs(view.lang, "实例已恢复：" + i.name, "Instance restored as " + i.name);
        break;
    }
    case EffectKind::ImportInstance: {
        auto src = view.import_path;
        if (src.empty())
            throw std::runtime_error("Choose a Prism instance folder first");
        auto runtime = root_;
        start_task(
            tr(view.lang, "导入 Prism 实例", "Import instance"),
            [root, runtime, src](const auto &c) {
                ImportOptions o;
                o.should_cancel = [&](size_t n, size_t b) {
                    if (c.progress &&
                        !c.progress({b, 0, "Copying " + std::to_string(n) + " files"}))
                        return true;
                    return c.cancelled && c.cancelled();
                };
                auto i = import_instance(runtime, root, src, o);
                return Json{{"ok", true}, {"status", "profile_imported"}, {"instance_id", i.id}};
            },
            false);
        break;
    }
    case EffectKind::OpenDiagnostic:
        if (e.row == 0) {
            chain = "switch-diagnostics";
            chain_args.clear();
        } else if (e.row == 1) {
            chain = "switchcraft-java25";
            chain_args.clear();
        }
        break;
    case EffectKind::RunAllAutoTests: {
        auto next = autotest_start_all(root_);
        view.autotest = autotest_load(root_);
        chain = next.target_nro;
        chain_args = next.next_args;
        log("Starting full 13-step automated device test queue -> " + chain + " " + chain_args);
        break;
    }
    case EffectKind::RunSingleAutoTest: {
        auto next = autotest_start_single(root_, e.value);
        view.autotest = autotest_load(root_);
        chain = next.target_nro;
        chain_args = next.next_args;
        log("Starting single device test step -> " + chain + " " + chain_args);
        break;
    }
    case EffectKind::ResumeAutoTests: {
        auto next = autotest_resume(root_);
        view.autotest = autotest_load(root_);
        if (next.finished) {
            view.notice = tr(view.lang, "队列中没有待执行的剩余测试项。",
                             "No pending tests left to resume.");
        } else {
            chain = next.target_nro;
            chain_args = next.next_args;
            log("Resuming device test queue -> " + chain + " " + chain_args);
        }
        break;
    }
    case EffectKind::ResetAutoTests:
        view.autotest = autotest_reset(root_);
        view.notice = tr(view.lang, "实机测试记录已清空。", "AutoTest records cleared.");
        log("AutoTest records cleared by user");
        break;
    case EffectKind::ToggleLanServer:
        if (lan_server.is_running()) {
            lan_server.stop();
            view.lan = lan_server.status();
            view.notice = tr(view.lang, "Wi-Fi 日志服务已停止。", "Wi-Fi log server stopped.");
            log("Wi-Fi LAN server stopped");
        } else {
            if (!network_ready) {
                if (services_.network_begin)
                    services_.network_begin();
                network_ready = true;
            }
            std::string err;
            if (lan_server.start(sd_root_, root_, services_.lan_bind_ip, services_.lan_port, &err)) {
                view.lan = lan_server.status();
                last_lan_requests_ = view.lan.requests_served;
                view.notice = trs(view.lang, "Wi-Fi 日志服务已开启：" + view.lan.url,
                                  "Wi-Fi server live at " + view.lan.url);
                log("Wi-Fi LAN server started at " + view.lan.url);
            } else {
                view.lan = lan_server.status();
                view.notice = err;
                log("Wi-Fi LAN server failed: " + err);
            }
        }
        break;
    case EffectKind::OpenLog:
        load_log_source(e.row);
        break;
    case EffectKind::ExportPlan:
        save_json_atomic(logs_ + "/launch-plan.json", view.plan);
        view.notice = tr(view.lang, "启动检查报告已导出至 launch-plan.json。",
                         "Report exported to launch-plan.json.");
        break;
    case EffectKind::CancelTask:
        job.cancel();
        view.notice = tr(view.lang, "正在安全取消后台任务...", "Cancelling safely...");
        break;
    case EffectKind::Close:
        if (view.transfer.active) {
            job.cancel();
            exit_when_idle = true;
        } else {
            close_requested = true;
        }
        break;
    }
}

void LauncherSession::input(Input i, int row) {
    if (i == Input::Close && view.transfer.active)
        exit_when_idle = true;
    try {
        for (const auto &e : transition(view, controller, i, row))
            handle(e);
    } catch (const std::exception &e) {
        view.notice = e.what();
        log(std::string("Launcher action: ") + e.what());
    }
}

bool LauncherSession::poll() {
    bool changed = false;
    if (lan_server.is_running()) {
        auto st = lan_server.status();
        if (st.requests_served != last_lan_requests_ || st.running != view.lan.running) {
            last_lan_requests_ = st.requests_served;
            view.lan = st;
            changed = true;
        }
    }
    job.reap();
    auto s = job.snapshot();
    if (!s.running && (!s.complete || task_seen_))
        return changed;
    changed = changed || s.running || (s.complete && !task_seen_);
    if (s.running && !s.message.empty() && s.message != last_progress_) {
        last_progress_ = s.message;
        log("Task progress: " + s.message + " bytes=" + std::to_string(s.bytes) + "/" +
            std::to_string(s.total));
    }
    view.transfer = {s.title,   s.message,        s.error,    s.bytes,    s.total,
                     s.running, !s.error.empty(), s.complete, s.cancelled};
    if (s.complete && !task_seen_) {
        task_seen_ = true;
        transition(view, controller, Input::TaskFinished);
        bool ok = s.error.empty() && s.result.is_object() && s.result.value("ok", false);
        view.transfer.failed = !ok && !s.cancelled;
        if (!ok && view.transfer.error.empty())
            view.transfer.error = s.result.is_object()
                                      ? s.result.value("status", std::string("Task failed"))
                                      : std::string("Task failed");
        if (s.result.is_object() && s.result.contains("details") &&
            s.result["details"].contains("error"))
            view.transfer.error = s.result["details"]["error"].get<std::string>();
        Json report = {{"title", s.title},
                       {"cancelled", s.cancelled},
                       {"error", s.error},
                       {"result", s.result}};
        save_json_atomic(logs_ + "/launcher-task-report.json", report);
        log("Task finished: " + s.title + " ok=" + std::to_string(ok) +
            " cancelled=" + std::to_string(s.cancelled) + " error=" + view.transfer.error);
        if (ok && s.result.value("status", std::string{}) == "launch_queued") {
            chain = "switchcraft-java25";
            chain_args.clear();
            view.notice = tr(view.lang, "Demo 启动计划校验通过，正在启动 Java 25。",
                             "Demo request validated. Starting Java 25.");
            log("Validated official Demo launch request; handing off to switchcraft-java25");
        }
        refresh();
        if (s.result.contains("instance_id") && ok) {
            auto id = s.result["instance_id"].get<std::string>();
            for (unsigned n = 0; n < view.instances.size(); n++)
                if (view.instances[n].id == id) {
                    view.selected_instance = n;
                    view.cursor = n;
                    break;
                }
        }
    }
    if (exit_when_idle && !view.transfer.active)
        close_requested = true;
    return changed;
}

void LauncherSession::finish() {
    lan_server.stop();
    view.lan = lan_server.status();
    job.cancel();
    job.wait();
    shutdown_download_transport();
    if (network_ready) {
        if (services_.network_end)
            services_.network_end();
        network_ready = false;
    }
}

} // namespace sc::ui
