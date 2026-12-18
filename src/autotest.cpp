#include "autotest.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace sc {
namespace {

const std::vector<AutoTestStepDef> &catalog_impl() {
    static const std::vector<AutoTestStepDef> kSteps = {
        {"native-platform", "switch-diagnostics", "基础平台与内存/SD/线程",
         "Platform RAM, SD & Threads", {}},
        {"native-ffi-vmem", "switch-diagnostics", "AAPCS64 FFI 闭包与虚拟内存",
         "AAPCS64 FFI, W^X & VMEM", {}},
        {"vulkan-offscreen", "switch-diagnostics", "NVK GPU 枚举与离屏渲染",
         "NVK Offscreen Fill & Triangle", {}},
        {"vulkan-profile", "switch-diagnostics", "Snapshot-6 Vulkan 1.2 特性集",
         "Snapshot-6 Vulkan 1.2 Profile", {}},
        {"vulkan-present", "switch-diagnostics", "SDL3 窗口与 VI 交换链呈现",
         "SDL3 Window & VI Swapchain", {}},
        {"jvm-hello", "switchcraft-java25", "Java 25 Zero 最小启动 (Hello)",
         "Java 25 Zero Hello (Class 69)", {"Hello from Horizon Java 25"}},
        {"jvm-jni-ffm", "switchcraft-java25", "Java 25 标准 JNI 与 FFM 套件",
         "Java 25 JNI & FFM Suite", {"JAVA25 JNI FFM SUITE PASS"}},
        {"jvm-agent", "switchcraft-java25", "JVMTI 启动字节码代理 (-javaagent)",
         "JVMTI Startup Agent", {"JAVA25_AGENT_SMOKE_PASS"}},
        {"sdl-ffm", "switchcraft-java25", "组合符号解析器与 SDL3 FFM",
         "Composed Resolver & SDL3 FFM", {"SWITCHCRAFT_SDL_FFM_PASS"}},
        {"lwjgl-core", "switchcraft-java25", "LWJGL 3.4.3 核心 JNI 与 Vulkan FFM",
         "LWJGL 3.4.3 Core JNI & Vulkan",
         {"SWITCHCRAFT_LWJGL_CORE_PASS", "SWITCHCRAFT_LWJGL_VULKAN_FFM_PASS"}},
        {"font-audio", "switchcraft-java25", "FreeType 字体与 OpenAL 回环",
         "FreeType & OpenAL Loopback", {"SWITCHCRAFT_FONT_AUDIO_JAVA_PASS"}},
        {"stb-shaders", "switchcraft-java25", "STB 图像与 Shaderc/SPIRV-Cross",
         "STB Image & Shader Compiler", {"SWITCHCRAFT_UTILITIES_JAVA_PASS"}},
        {"vulkan-vma", "switchcraft-java25", "Java SDL3/Vulkan 60帧呈现与 VMA",
         "Java Vulkan 60-Frame & VMA", {"PRESENTATION_PASS frames=60"}},
    };
    return kSteps;
}

void recompute_counts(AutoTestSuiteState &state) {
    state.passed_count = 0;
    state.failed_count = 0;
    state.crashed_count = 0;
    state.pending_count = 0;
    for (const auto &s : state.steps) {
        if (s.status == "pass")
            ++state.passed_count;
        else if (s.status == "fail")
            ++state.failed_count;
        else if (s.status == "crashed")
            ++state.crashed_count;
        else if (s.status == "pending" || s.status == "running")
            ++state.pending_count;
    }
}

AutoTestSuiteState default_state() {
    AutoTestSuiteState s;
    for (const auto &def : catalog_impl()) {
        AutoTestStepState row;
        row.id = def.id;
        row.target_nro = def.target_nro;
        row.title_zh = def.title_zh;
        row.title_en = def.title_en;
        row.status = "untested";
        s.steps.push_back(std::move(row));
    }
    recompute_counts(s);
    return s;
}

std::string make_run_id() {
    std::time_t now = std::time(nullptr);
    char buf[32]{};
    if (auto *tm = std::gmtime(&now)) {
        std::snprintf(buf, sizeof(buf), "%04d%02d%02d-%02d%02d%02d",
                      tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                      tm->tm_hour, tm->tm_min, tm->tm_sec);
    } else {
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(now));
    }
    return buf;
}

void fill_next(ScAutoTestNext &next, const AutoTestStepState *step) {
    std::memset(&next, 0, sizeof(next));
    if (step) {
        std::snprintf(next.target_nro, sizeof(next.target_nro), "%s", step->target_nro.c_str());
        std::snprintf(next.next_args, sizeof(next.next_args), "--autotest=%s", step->id.c_str());
        next.finished = false;
    } else {
        std::snprintf(next.target_nro, sizeof(next.target_nro), "%s", "minecraft-launcher");
        std::snprintf(next.next_args, sizeof(next.next_args), "%s", "--autotest-done");
        next.finished = true;
    }
}

} // namespace

const std::vector<AutoTestStepDef> &autotest_catalog() { return catalog_impl(); }

std::string autotest_state_path(const std::string &runtime_root) {
    return runtime_root + "/logs/autotest-state.json";
}

AutoTestSuiteState autotest_load(const std::string &runtime_root) {
    AutoTestSuiteState state = default_state();
    std::string path = autotest_state_path(runtime_root);
    if (!file_exists(path))
        return state;
    try {
        Json j = read_json(path);
        state.run_id = j.value("run_id", std::string{});
        state.active = j.value("active", false);
        state.current_index = j.value("current_index", 0u);
        if (j.contains("steps") && j["steps"].is_array()) {
            for (const auto &entry : j["steps"]) {
                if (!entry.is_object())
                    continue;
                std::string id = entry.value("id", std::string{});
                for (auto &row : state.steps) {
                    if (row.id == id) {
                        row.status = entry.value("status", row.status);
                        row.detail = entry.value("detail", std::string{});
                        row.stdout_log = entry.value("stdout_log", std::string{});
                        row.stderr_log = entry.value("stderr_log", std::string{});
                        row.elapsed_ms = entry.value("elapsed_ms", uint64_t{0});
                        break;
                    }
                }
            }
        }
        recompute_counts(state);
    } catch (...) {
        return default_state();
    }
    return state;
}

void autotest_save(const std::string &runtime_root, const AutoTestSuiteState &state) {
    AutoTestSuiteState copy = state;
    recompute_counts(copy);
    std::filesystem::create_directories(runtime_root + "/logs");
    Json steps_json = Json::array();
    for (const auto &row : copy.steps) {
        steps_json.push_back(Json{
            {"id", row.id},
            {"target_nro", row.target_nro},
            {"title_zh", row.title_zh},
            {"title_en", row.title_en},
            {"status", row.status},
            {"detail", row.detail},
            {"stdout_log", row.stdout_log},
            {"stderr_log", row.stderr_log},
            {"elapsed_ms", row.elapsed_ms},
        });
    }
    Json out = {
        {"schema_version", 1},
        {"hardware_verification", "NOT TESTED"},
        {"run_id", copy.run_id},
        {"active", copy.active},
        {"current_index", copy.current_index},
        {"summary", {
            {"total", copy.steps.size()},
            {"passed", copy.passed_count},
            {"failed", copy.failed_count},
            {"crashed", copy.crashed_count},
            {"pending", copy.pending_count},
        }},
        {"steps", steps_json},
    };
    save_json_atomic(autotest_state_path(runtime_root), out);
}

AutoTestSuiteState autotest_reconcile_crashed(const std::string &runtime_root) {
    AutoTestSuiteState state = autotest_load(runtime_root);
    bool changed = false;
    for (auto &row : state.steps) {
        if (row.status == "running") {
            row.status = "crashed";
            if (row.detail.empty())
                row.detail = "Process terminated or aborted before recording result";
            changed = true;
        }
    }
    if (state.active) {
        state.active = false;
        changed = true;
    }
    recompute_counts(state);
    if (changed)
        autotest_save(runtime_root, state);
    return state;
}

ScAutoTestNext autotest_start_all(const std::string &runtime_root) {
    AutoTestSuiteState state = default_state();
    state.run_id = make_run_id();
    state.active = true;
    state.current_index = 0;
    for (auto &row : state.steps)
        row.status = "pending";
    if (!state.steps.empty())
        state.steps[0].status = "running";
    autotest_save(runtime_root, state);
    ScAutoTestNext next{};
    fill_next(next, state.steps.empty() ? nullptr : &state.steps[0]);
    return next;
}

ScAutoTestNext autotest_start_single(const std::string &runtime_root, const std::string &step_id) {
    AutoTestSuiteState state = autotest_load(runtime_root);
    if (state.run_id.empty())
        state.run_id = make_run_id();
    state.active = true;
    const AutoTestStepState *chosen = nullptr;
    for (size_t i = 0; i < state.steps.size(); ++i) {
        if (state.steps[i].id == step_id) {
            state.steps[i].status = "running";
            state.steps[i].detail.clear();
            state.steps[i].elapsed_ms = 0;
            state.current_index = unsigned(i);
            chosen = &state.steps[i];
        } else if (state.steps[i].status == "running" || state.steps[i].status == "pending") {
            state.steps[i].status = "untested";
        }
    }
    if (!chosen)
        state.active = false;
    autotest_save(runtime_root, state);
    ScAutoTestNext next{};
    fill_next(next, chosen);
    return next;
}

ScAutoTestNext autotest_resume(const std::string &runtime_root) {
    AutoTestSuiteState state = autotest_reconcile_crashed(runtime_root);
    const AutoTestStepState *chosen = nullptr;
    for (size_t i = 0; i < state.steps.size(); ++i) {
        if (state.steps[i].status == "pending") {
            state.steps[i].status = "running";
            state.current_index = unsigned(i);
            chosen = &state.steps[i];
            break;
        }
    }
    state.active = chosen != nullptr;
    if (state.run_id.empty())
        state.run_id = make_run_id();
    autotest_save(runtime_root, state);
    ScAutoTestNext next{};
    fill_next(next, chosen);
    return next;
}

AutoTestSuiteState autotest_reset(const std::string &runtime_root) {
    AutoTestSuiteState state = default_state();
    autotest_save(runtime_root, state);
    return state;
}

} // namespace sc

extern "C" {

bool sc_autotest_evaluate_output(const char *step_id, int status_code,
                                 const char *stdout_path, char *detail,
                                 size_t detail_capacity) {
    auto write_detail = [&](const char *msg) {
        if (detail && detail_capacity)
            std::snprintf(detail, detail_capacity, "%s", msg ? msg : "");
    };
    if (!step_id || !*step_id) {
        write_detail("Missing step ID");
        return false;
    }
    if (status_code != 0) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Non-zero exit/status code: %d", status_code);
        write_detail(buf);
        return false;
    }
    const std::vector<std::string> *markers = nullptr;
    for (const auto &def : sc::autotest_catalog()) {
        if (def.id == step_id) {
            markers = &def.required_markers;
            break;
        }
    }
    if (!markers) {
        write_detail("Unknown test step ID");
        return false;
    }
    if (markers->empty()) {
        write_detail("Completed without error");
        return true;
    }
    if (!stdout_path || !*stdout_path) {
        write_detail("VM stdout capture path missing");
        return false;
    }
    std::ifstream in(stdout_path, std::ios::binary);
    if (!in) {
        write_detail("Unable to open VM stdout capture");
        return false;
    }
    std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    for (const auto &marker : *markers) {
        if (contents.find(marker) == std::string::npos) {
            std::string msg = "Missing pass marker: " + marker;
            write_detail(msg.c_str());
            return false;
        }
    }
    write_detail("All required pass markers verified in stdout");
    return true;
}

bool sc_autotest_record_and_advance(const char *runtime_root, const char *step_id,
                                    bool passed, uint64_t elapsed_ms,
                                    const char *detail, const char *stdout_log,
                                    const char *stderr_log, ScAutoTestNext *next) {
    if (!runtime_root || !step_id || !next)
        return false;
    sc::AutoTestSuiteState state = sc::autotest_load(runtime_root);
    bool found = false;
    for (size_t i = 0; i < state.steps.size(); ++i) {
        if (state.steps[i].id == step_id) {
            state.steps[i].status = passed ? "pass" : "fail";
            state.steps[i].elapsed_ms = elapsed_ms;
            state.steps[i].detail = detail ? detail : (passed ? "PASS" : "FAIL");
            if (stdout_log && *stdout_log)
                state.steps[i].stdout_log = stdout_log;
            if (stderr_log && *stderr_log)
                state.steps[i].stderr_log = stderr_log;
            state.current_index = unsigned(i);
            found = true;
            break;
        }
    }
    const sc::AutoTestStepState *upcoming = nullptr;
    if (state.active) {
        for (size_t i = 0; i < state.steps.size(); ++i) {
            if (state.steps[i].status == "pending") {
                state.steps[i].status = "running";
                state.current_index = unsigned(i);
                upcoming = &state.steps[i];
                break;
            }
        }
    }
    state.active = upcoming != nullptr;
    sc::autotest_save(runtime_root, state);
    std::memset(next, 0, sizeof(*next));
    if (upcoming) {
        std::snprintf(next->target_nro, sizeof(next->target_nro), "%s", upcoming->target_nro.c_str());
        std::snprintf(next->next_args, sizeof(next->next_args), "--autotest=%s", upcoming->id.c_str());
        next->finished = false;
    } else {
        std::snprintf(next->target_nro, sizeof(next->target_nro), "%s", "minecraft-launcher");
        std::snprintf(next->next_args, sizeof(next->next_args), "%s", "--autotest-done");
        next->finished = true;
    }
    return found;
}

const char *sc_autotest_parse_arg(int argc, char **argv, bool *is_autotest) {
    if (is_autotest)
        *is_autotest = false;
    for (int i = 1; i < argc; ++i) {
        if (!argv[i])
            continue;
        if (std::strncmp(argv[i], "--autotest=", 11) == 0 && argv[i][11] != '\0') {
            if (is_autotest)
                *is_autotest = true;
            return argv[i] + 11;
        }
        if (std::strncmp(argv[i], "--test=", 7) == 0 && argv[i][7] != '\0') {
            if (is_autotest)
                *is_autotest = false;
            return argv[i] + 7;
        }
    }
    return nullptr;
}

} // extern "C"
