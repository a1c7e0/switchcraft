#include "autotest.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

static void write_file(const std::filesystem::path &p, const std::string &content) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary);
    out << content;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    std::filesystem::path base(argv[1]);
    std::string runtime = (base / "mc-runtime").string();
    std::filesystem::create_directories(runtime + "/logs");

    // 1. Validate 13-step catalog uniqueness and target distribution (5 + 8).
    const auto &catalog = sc::autotest_catalog();
    assert(catalog.size() == 13);
    std::set<std::string> ids;
    int diag_count = 0, java_count = 0;
    for (const auto &step : catalog) {
        assert(!step.id.empty());
        assert(!step.title_zh.empty() && !step.title_en.empty());
        assert(ids.insert(step.id).second);
        if (step.target_nro == "switch-diagnostics")
            ++diag_count;
        else if (step.target_nro == "switchcraft-java25") {
            ++java_count;
            assert(!step.required_markers.empty());
        } else {
            assert(false && "Unexpected target_nro");
        }
    }
    assert(diag_count == 5 && java_count == 8);

    // 2. CLI parsing (--autotest= vs --test= vs absent).
    bool is_auto = false;
    char a0[] = "nro", a1[] = "--autotest=jvm-hello", a2[] = "--test=vulkan-offscreen";
    char *argv_auto[] = {a0, a1};
    const char *parsed = sc_autotest_parse_arg(2, argv_auto, &is_auto);
    assert(parsed && std::strcmp(parsed, "jvm-hello") == 0 && is_auto);

    char *argv_single[] = {a0, a2};
    parsed = sc_autotest_parse_arg(2, argv_single, &is_auto);
    assert(parsed && std::strcmp(parsed, "vulkan-offscreen") == 0 && !is_auto);

    char *argv_none[] = {a0};
    assert(sc_autotest_parse_arg(1, argv_none, &is_auto) == nullptr && !is_auto);

    // 3. Stdout marker evaluation rules.
    char detail[256]{};
    assert(sc_autotest_evaluate_output("native-platform", 0, nullptr, detail, sizeof(detail)));
    assert(!sc_autotest_evaluate_output("native-platform", 2, nullptr, detail, sizeof(detail)));
    assert(!sc_autotest_evaluate_output("unknown-step", 0, nullptr, detail, sizeof(detail)));

    auto lwjgl_log = base / "lwjgl.log";
    write_file(lwjgl_log, "boot ok\nSWITCHCRAFT_LWJGL_CORE_PASS\n");
    assert(!sc_autotest_evaluate_output("lwjgl-core", 0, lwjgl_log.c_str(), detail, sizeof(detail)));
    write_file(lwjgl_log, "SWITCHCRAFT_LWJGL_CORE_PASS\nSWITCHCRAFT_LWJGL_VULKAN_FFM_PASS\n");
    assert(sc_autotest_evaluate_output("lwjgl-core", 0, lwjgl_log.c_str(), detail, sizeof(detail)));

    auto vma_log = base / "vma.log";
    write_file(vma_log, "init\nPRESENTATION_PASS frames=60\n");
    assert(sc_autotest_evaluate_output("vulkan-vma", 0, vma_log.c_str(), detail, sizeof(detail)));

    // 4. Queue orchestration + crash reconciliation + resume + full completion chain.
    ScAutoTestNext next = sc::autotest_start_all(runtime);
    assert(!next.finished);
    assert(std::string(next.target_nro) == "switch-diagnostics");
    assert(std::string(next.next_args) == "--autotest=native-platform");
    auto st = sc::autotest_load(runtime);
    assert(st.active && st.steps[0].status == "running" && st.steps[1].status == "pending");

    // Advance steps 0 and 1 cleanly.
    assert(sc_autotest_record_and_advance(runtime.c_str(), "native-platform", true, 41, "PASS", "", "", &next));
    assert(!next.finished && std::string(next.next_args) == "--autotest=native-ffi-vmem");

    // Simulate step 1 crashing in its isolated child process -> left "running" on disk.
    st = sc::autotest_reconcile_crashed(runtime);
    assert(!st.active);
    assert(st.crashed_count == 1 && st.steps[1].status == "crashed");
    assert(st.passed_count == 1 && st.steps[2].status == "pending");

    // Resume picks up at step 2 (vulkan-offscreen), leaving step 1 marked crashed.
    next = sc::autotest_resume(runtime);
    assert(!next.finished);
    assert(std::string(next.target_nro) == "switch-diagnostics");
    assert(std::string(next.next_args) == "--autotest=vulkan-offscreen");

    // Advance all remaining steps (2..12) and confirm automatic return to minecraft-launcher.nro.
    for (size_t i = 2; i < catalog.size(); ++i) {
        assert(sc_autotest_record_and_advance(runtime.c_str(), catalog[i].id.c_str(), true, 10 + i,
                                              "PASS", "", "", &next));
        if (i + 1 < catalog.size()) {
            assert(!next.finished);
            assert(std::string(next.target_nro) == catalog[i + 1].target_nro);
            assert(std::string(next.next_args) == ("--autotest=" + catalog[i + 1].id));
        } else {
            assert(next.finished);
            assert(std::string(next.target_nro) == "minecraft-launcher");
            assert(std::string(next.next_args) == "--autotest-done");
        }
    }

    st = sc::autotest_load(runtime);
    assert(!st.active && st.passed_count == 12 && st.crashed_count == 1 && st.pending_count == 0);

    // 5. Reset returns all 13 rows to untested.
    st = sc::autotest_reset(runtime);
    assert(!st.active && st.passed_count == 0 && st.crashed_count == 0 && st.pending_count == 0);
    for (const auto &row : st.steps)
        assert(row.status == "untested");

    // 6. Single-step mode does not queue remaining steps.
    next = sc::autotest_start_single(runtime, "jvm-hello");
    assert(!next.finished);
    assert(std::string(next.target_nro) == "switchcraft-java25");
    assert(std::string(next.next_args) == "--autotest=jvm-hello");
    assert(sc_autotest_record_and_advance(runtime.c_str(), "jvm-hello", true, 55, "OK", "", "", &next));
    assert(next.finished);
    assert(std::string(next.target_nro) == "minecraft-launcher");

    std::printf("AUTOTEST_HOST_PASS\n");
    return 0;
}
