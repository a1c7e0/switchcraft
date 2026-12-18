#include "diagnostics_internal.h"
#include "platform.h"
#include <switchcraft/autotest.h>
#include <stdio.h>
#include <string.h>

static bool run_step_by_id(const char *step, bool is_autotest,
                           bool *gpu_exit_required, char *detail,
                           size_t detail_cap) {
    if (!step) return false;
    if (strcmp(step, "native-platform") == 0) {
        bool m = sc_memory();
        bool f = sc_fs_test();
        bool t = sc_thread_test();
        snprintf(detail, detail_cap, "mem=%s fs=%s thread=%s",
                 m ? "PASS" : "FAIL", f ? "PASS" : "FAIL", t ? "PASS" : "FAIL");
        return m && f && t;
    }
    if (strcmp(step, "native-ffi-vmem") == 0) {
        bool ok = sc_ffi_vmem_run();
        snprintf(detail, detail_cap, "libffi downcalls, W^X closures & js_vmem: %s",
                 ok ? "PASS" : "FAIL");
        return ok;
    }
    if (strcmp(step, "vulkan-offscreen") == 0) {
        bool ok = sc_vulkan_offscreen_suite(gpu_exit_required);
        snprintf(detail, detail_cap, "NVK enumerate, fill/readback & triangle: %s",
                 ok ? "PASS" : "FAIL");
        return ok;
    }
    if (strcmp(step, "vulkan-profile") == 0) {
        bool ok = sc_vulkan_present_run(false, 0, gpu_exit_required);
        snprintf(detail, detail_cap, "Snapshot-6 Vulkan 1.2 feature/extension check: %s",
                 ok ? "PASS" : "FAIL");
        return ok;
    }
    if (strcmp(step, "vulkan-present") == 0) {
        unsigned frames = is_autotest ? 120u : 300u;
        bool ok = sc_vulkan_present_run(true, frames, gpu_exit_required);
        snprintf(detail, detail_cap, "SDL3/NVK VI swapchain (%u frames): %s",
                 frames, ok ? "PASS" : "FAIL");
        return ok;
    }
    snprintf(detail, detail_cap, "Unknown diagnostic step: %s", step);
    return false;
}

int main(int argc, char **argv) {
    sc_init("switch-diagnostics");
    bool gpu_exit_required = false;
    bool is_autotest = false;
    const char *cli_step = sc_autotest_parse_arg(argc, argv, &is_autotest);

    if (cli_step) {
        char detail[256] = {0};
        u64 start_ns = armTicksToNs(armGetSystemTick());
        bool ok = run_step_by_id(cli_step, is_autotest, &gpu_exit_required,
                                 detail, sizeof(detail));
        u64 elapsed_ms = (armTicksToNs(armGetSystemTick()) - start_ns) / 1000000ull;
        sc_log("CLI step=%s result=%s elapsed=%llums detail=%s\n",
               cli_step, ok ? "PASS" : "FAIL", (unsigned long long)elapsed_ms, detail);
        if (is_autotest) {
            ScAutoTestNext next = {0};
            if (sc_autotest_record_and_advance(SC_ROOT, cli_step, ok, elapsed_ms,
                                               detail, SC_LOGS "/switch-diagnostics.log",
                                               "", &next)) {
                sc_chain_args(next.target_nro, next.next_args);
            } else {
                sc_chain_args("minecraft-launcher", "--autotest-done");
            }
        }
        sc_exit();
        if (gpu_exit_required) svcExitProcess();
        return ok ? 0 : 1;
    }

    const char *items[] = {
        "Platform RAM, SD roundtrip & Threads",
        "Native FFI, W^X closures & VMEM",
        "NVK GPU enumerate, fill & offscreen triangle",
        "Snapshot-6 Vulkan 1.2 feature profile",
        "SDL3 / NVK VI swapchain presentation (300 frames)",
        "Switch to Java 25 Diagnostics Host",
        "Return to Minecraft Launcher"
    };
    const char *step_ids[] = {
        "native-platform", "native-ffi-vmem", "vulkan-offscreen",
        "vulkan-profile", "vulkan-present"
    };
    int selected = 0;
    bool redraw = true;
    u64 keys = 0;
    char last_status[256] = "Ready (hardware NOT TESTED)";

    while (sc_frame(&keys)) {
        if (keys & HidNpadButton_Down) { selected = (selected + 1) % 7; redraw = true; }
        if (keys & HidNpadButton_Up) { selected = (selected + 6) % 7; redraw = true; }
        if (redraw) {
            consoleClear();
            printf("SWITCHCRAFT UNIFIED NATIVE & VULKAN DIAGNOSTICS 0.1.0\n\n");
            printf("Use application-mode hbmenu for full memory & NVK access.\n");
            printf("Last result: %s\n\n", last_status);
            for (int i = 0; i < 7; i++) {
                printf("%s %s\n", selected == i ? ">" : " ", items[i]);
            }
            printf("\nD-pad: select | A: run | +: exit\nLogs: " SC_LOGS "/switch-diagnostics.log\n\n");
            redraw = false;
        }
        if (keys & HidNpadButton_A) {
            if (selected < 5) {
                char detail[256] = {0};
                bool ok = run_step_by_id(step_ids[selected], false, &gpu_exit_required,
                                         detail, sizeof(detail));
                snprintf(last_status, sizeof(last_status), "%s -> %s",
                         step_ids[selected], ok ? "PASS" : "FAIL");
                redraw = true;
                if (gpu_exit_required) break;
            } else if (selected == 5 && sc_chain("switchcraft-java25")) {
                break;
            } else if (selected == 6 && sc_chain("minecraft-launcher")) {
                break;
            }
        }
    }
    sc_exit();
    if (gpu_exit_required) svcExitProcess();
    return 0;
}
