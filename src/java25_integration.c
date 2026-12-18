/* Unified OpenJDK 25 Zero host: Minecraft Demo launch + all Java 25/JNI/FFM/LWJGL/Vulkan modes. */
#include "platform.h"
#include "build-info.h"
#include <jni.h>
#include <switchcraft/autotest.h>
#include <switchcraft/java25_menu.h>
#include <javaswitch/runtime.h>
#include <javaswitch/native_resolver.h>
#include <switchcraft/composite_resolver.h>
#include <switchcraft/native_symbols_jni.h>
#include <switchcraft/minecraft_launch.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Retain physical budget for VM Alias mappings. The loader may override this. */
size_t __nx_heap_size = 256u * 1024u * 1024u;
u64 __nx_exception_stack_size = 64u * 1024u;
u8 __nx_exception_stack[64u * 1024u] __attribute__((aligned(16)));

void __libnx_exception_handler(ThreadExceptionDump *dump) {
    sc_diag_exception(dump);
}

static Thread worker;
static atomic_bool finished;
static JsLaunchResult launch_result = {JS_UNAVAILABLE, "not-started"};
static int launch_status = JS_UNAVAILABLE;
static char vm_stdout[192], vm_stderr[192];

static const char *const base_options[] = {
    "--add-exports=java.base/jdk.internal.misc=ALL-UNNAMED",
    "--enable-native-access=ALL-UNNAMED",
    "-Dorg.lwjgl.system.allocator=system",
    "-Djava.awt.headless=true"
};
static const char *const jni_ffm_options[] = {
    "--add-exports=java.base/jdk.internal.misc=ALL-UNNAMED",
    "--enable-native-access=ALL-UNNAMED",
    "-Djs.option.forwarded=yes"
};
static const char *const jni_ffm_arguments[] = {
    SC_ROOT "/tmp"
};
static const char *const agent_options[] = {
    "-javaagent:" SC_ROOT "/tests/java25-agent-smoke-agent.jar=premain-argument-forwarded",
    "-Dagent.smoke.property=property-forwarded"
};
static const char *const agent_arguments[] = {
    "main-argument-forwarded"
};

/* The SD package verifies these unmodified upstream JARs against the lock. */
static const char smoke_classpath[] =
    SC_ROOT "/launchers/switchcraft-lwjgl-horizon.jar;"
    SC_ROOT "/tests/switchcraft-native-smoke.jar;"
    SC_ROOT "/libraries/lwjgl-3.4.3.jar;"
    SC_ROOT "/libraries/lwjgl-sdl-3.4.3.jar;"
    SC_ROOT "/libraries/lwjgl-vulkan-3.4.3.jar;"
    SC_ROOT "/libraries/lwjgl-freetype-3.4.3.jar;"
    SC_ROOT "/libraries/lwjgl-openal-3.4.3.jar;"
    SC_ROOT "/libraries/lwjgl-stb-3.4.3.jar;"
    SC_ROOT "/libraries/lwjgl-vma-3.4.3.jar;"
    SC_ROOT "/libraries/lwjgl-shaderc-3.4.3.jar;"
    SC_ROOT "/libraries/lwjgl-spvc-3.4.3.jar;"
    SC_ROOT "/libraries/jspecify-1.0.0.jar";

static ScMinecraftLaunchRequest minecraft_request;
static const char *minecraft_arguments[SC_MC_LAUNCH_MAX_ARGS];
static const char *minecraft_options[SC_MC_LAUNCH_MAX_OPTIONS];
static const char *const *selected_options = base_options;
static size_t selected_option_count = sizeof(base_options) / sizeof(base_options[0]);
static bool minecraft_launch = false;

static JsLaunchRequest request = {
    .abi_version = JS_ABI_VERSION,
    .required_java_major = 25,
    .backend = "openjdk25",
    .classpath = SC_ROOT "/tests/java25-hello.jar",
    .main_class = "HelloHorizon25",
    .heap_mib = 128
};

static jint java25_smoke_native_add(JNIEnv *env, jclass klass, jint left, jint right) {
    (void)env;
    (void)klass;
    return left + right;
}

static int register_java25_smoke_and_native(void *vm, void *opaque_env, void *context) {
    int base_rc = sc_register_native_symbols(vm, opaque_env, context);
    if (base_rc != 0) return base_rc;
    JNIEnv *env = (JNIEnv *)opaque_env;
    jclass klass = (*env)->FindClass(env, "org/javaswitch/test/Java25Smoke");
    if (klass == NULL || (*env)->ExceptionCheck(env)) {
        sc_log("Java25Smoke FindClass failed; pending_exception=%d\n",
               (*env)->ExceptionCheck(env));
        return -1;
    }
    JNINativeMethod methods[] = {
        {"nativeAdd", "(II)I", (void *)java25_smoke_native_add}
    };
    jint rc = (*env)->RegisterNatives(env, klass, methods, 1);
    (*env)->DeleteLocalRef(env, klass);
    if (rc != JNI_OK || (*env)->ExceptionCheck(env)) {
        sc_log("Java25Smoke RegisterNatives failed result=%d\n", rc);
        return -1;
    }
    return 0;
}

static void run_vm(void *unused) {
    (void)unused;
    sc_diag_stage(2);
    launch_status = js_runtime_launch_with_options(
        &request, selected_options, selected_option_count, &launch_result);
    atomic_store_explicit(&finished, true, memory_order_release);
}

static bool check_symbol(const char *module, const char *symbol) {
    uintptr_t address = 0;
    int status = js_native_symbol_lookup(module, symbol, &address);
    sc_log("Resolver module=%s symbol=%s status=%d address=%s\n",
           module, symbol, status, address ? "present" : "missing");
    return status == JS_OK && address != 0;
}

typedef enum {
    MODE_NONE = 0,
    MODE_HELLO,
    MODE_JNI_FFM,
    MODE_AGENT,
    MODE_SDL_FFM,
    MODE_LWJGL_CORE,
    MODE_VULKAN_VMA,
    MODE_FONT_AUDIO,
    MODE_STB_SHADERS
} TestMode;

static TestMode mode_from_step_id(const char *step) {
    if (!step) return MODE_NONE;
    if (strcmp(step, "jvm-hello") == 0) return MODE_HELLO;
    if (strcmp(step, "jvm-jni-ffm") == 0) return MODE_JNI_FFM;
    if (strcmp(step, "jvm-agent") == 0) return MODE_AGENT;
    if (strcmp(step, "sdl-ffm") == 0) return MODE_SDL_FFM;
    if (strcmp(step, "lwjgl-core") == 0) return MODE_LWJGL_CORE;
    if (strcmp(step, "vulkan-vma") == 0) return MODE_VULKAN_VMA;
    if (strcmp(step, "font-audio") == 0) return MODE_FONT_AUDIO;
    if (strcmp(step, "stb-shaders") == 0) return MODE_STB_SHADERS;
    return MODE_NONE;
}

int main(int argc, char **argv) {
    sc_init("switchcraft-java25");
    sc_mkdirs(SC_ROOT "/tmp");
    u64 attempt_start_tick = armGetSystemTick();
    sc_log("Unified OpenJDK 25 Zero host + composed JDK/SDL/LWJGL/Vulkan resolver; hardware NOT TESTED.\n");
    sc_memory();
    sc_log("Native heap=%zu loader override=%d bytes=%llu; worker stack=4 MiB\n",
           __nx_heap_size, envHasHeapOverride(),
           (unsigned long long)(envHasHeapOverride() ? envGetHeapOverrideSize() : 0));

    bool is_autotest = false;
    const char *cli_step = sc_autotest_parse_arg(argc, argv, &is_autotest);
    TestMode mode = mode_from_step_id(cli_step);
    bool selected = (mode != MODE_NONE);

    char launch_error[512] = {0};
    if (!cli_step) {
        int pending = sc_minecraft_launch_consume(SC_ROOT, &minecraft_request,
                                                  launch_error, sizeof(launch_error));
        if (pending) {
            minecraft_launch = true;
            selected = true;
            request.classpath = minecraft_request.classpath;
            request.main_class = minecraft_request.main_class;
            request.arguments = minecraft_arguments;
            request.argument_count = minecraft_request.argument_count;
            request.heap_mib = minecraft_request.heap_mib;
            request.on_vm_ready = sc_register_native_symbols;
            for (size_t i = 0; i < minecraft_request.argument_count; i++)
                minecraft_arguments[i] = minecraft_request.arguments[i];
            for (size_t i = 0; i < minecraft_request.option_count; i++)
                minecraft_options[i] = minecraft_request.options[i];
            selected_options = minecraft_options;
            selected_option_count = minecraft_request.option_count;
            sc_log("Validated pending Demo request: 26.4-snapshot-6 Java=25 Vulkan heap=%u MiB\n",
                   request.heap_mib);
            if (chdir(minecraft_request.game_directory) != 0) {
                sc_log("Cannot set game directory errno=%d; launch skipped\n", errno);
                selected = false;
            }
        } else if (launch_error[0] &&
                   strcmp(launch_error, "No pending Minecraft launch request")) {
            sc_log("Pending Demo request rejected: %s\n", launch_error);
        }
    }

    if (cli_step && !selected) {
        sc_log("Unknown CLI step '%s'\n", cli_step);
        launch_status = JS_BAD_ARGUMENT;
        launch_result.stage = "unknown-cli-step";
        goto done;
    }

    if (!selected) {
        char menu[768];
        int menu_size = sc_java25_menu_format(menu, sizeof(menu), SC_BUILD_REVISION);
        if (menu_size > 0) {
            printf("\x1b[2J\x1b[H%s", menu);
            fflush(stdout);
            consoleUpdate(NULL);
        }
        u64 keys = 0;
        while (sc_frame(&keys)) {
            if (keys & HidNpadButton_A) { mode = MODE_HELLO; selected = true; break; }
            if (keys & HidNpadButton_X) { mode = MODE_JNI_FFM; selected = true; break; }
            if (keys & HidNpadButton_Y) { mode = MODE_AGENT; selected = true; break; }
            if (keys & HidNpadButton_ZR) { mode = MODE_SDL_FFM; selected = true; break; }
            if (keys & HidNpadButton_ZL) { mode = MODE_LWJGL_CORE; selected = true; break; }
            if (keys & HidNpadButton_B) { mode = MODE_VULKAN_VMA; selected = true; break; }
            if (keys & HidNpadButton_R) { mode = MODE_FONT_AUDIO; selected = true; break; }
            if (keys & HidNpadButton_L) { mode = MODE_STB_SHADERS; selected = true; break; }
        }
    }

    if (!selected) {
        sc_exit();
        return 0;
    }

    attempt_start_tick = armGetSystemTick();
    if (appletGetAppletType() != AppletType_Application) {
        sc_log("Application-mode hbmenu is required; VM startup skipped.\n");
        launch_status = JS_UNAVAILABLE;
        launch_result.stage = "applet-mode-restricted";
        goto done;
    }

    if (!minecraft_launch) {
        switch (mode) {
        case MODE_HELLO:
            request.classpath = SC_ROOT "/tests/java25-hello.jar";
            request.main_class = "HelloHorizon25";
            request.on_vm_ready = sc_register_native_symbols;
            break;
        case MODE_JNI_FFM:
            request.classpath = SC_ROOT "/tests/java25-tests.jar";
            request.main_class = "org/javaswitch/test/Java25Smoke";
            request.arguments = jni_ffm_arguments;
            request.argument_count = sizeof(jni_ffm_arguments) / sizeof(jni_ffm_arguments[0]);
            request.on_vm_ready = register_java25_smoke_and_native;
            selected_options = jni_ffm_options;
            selected_option_count = sizeof(jni_ffm_options) / sizeof(jni_ffm_options[0]);
            break;
        case MODE_AGENT:
            request.classpath = SC_ROOT "/tests/java25-agent-smoke-app.jar";
            request.main_class = "AgentSmoke";
            request.arguments = agent_arguments;
            request.argument_count = sizeof(agent_arguments) / sizeof(agent_arguments[0]);
            request.on_vm_ready = sc_register_native_symbols;
            selected_options = agent_options;
            selected_option_count = sizeof(agent_options) / sizeof(agent_options[0]);
            break;
        case MODE_SDL_FFM:
            request.classpath = SC_ROOT "/tests/switchcraft-native-smoke.jar";
            request.main_class = "org/switchcraft/runtime/HorizonResolverSmoke";
            request.on_vm_ready = sc_register_native_symbols;
            break;
        case MODE_LWJGL_CORE:
            request.classpath = smoke_classpath;
            request.main_class = "org/switchcraft/runtime/LwjglCoreSmoke";
            request.on_vm_ready = sc_register_native_symbols;
            break;
        case MODE_VULKAN_VMA:
            request.classpath = smoke_classpath;
            request.main_class = "org/switchcraft/runtime/HorizonGraphicsSmoke";
            request.on_vm_ready = sc_register_native_symbols;
            break;
        case MODE_FONT_AUDIO:
            request.classpath = smoke_classpath;
            request.main_class = "org/switchcraft/runtime/HorizonFontAudioSmoke";
            request.on_vm_ready = sc_register_native_symbols;
            break;
        case MODE_STB_SHADERS:
            request.classpath = smoke_classpath;
            request.main_class = "org/switchcraft/runtime/HorizonUtilitiesSmoke";
            request.on_vm_ready = sc_register_native_symbols;
            break;
        case MODE_NONE:
            break;
        }
    }

    int rc = sc_install_composite_resolver();
    sc_log("STAGE install combined resolver=%d\n", rc);
    if (rc != JS_OK) {
        launch_result.stage = "resolver-install-failed";
        goto done;
    }

    bool symbols_ok = check_symbol("java", "JNI_OnLoad_java");
    if (mode == MODE_AGENT)
        symbols_ok &= check_symbol("instrument", "JNI_OnLoad_instrument");
    if (mode == MODE_SDL_FFM || mode == MODE_LWJGL_CORE || mode == MODE_VULKAN_VMA ||
        mode == MODE_FONT_AUDIO || mode == MODE_STB_SHADERS || minecraft_launch) {
        symbols_ok &= check_symbol("SDL3", "SDL_CreateWindow") &&
                      check_symbol("SDL3", "SDL_Vulkan_CreateSurface") &&
                      check_symbol("vulkan", "vkGetInstanceProcAddr");
    }
    if (mode == MODE_LWJGL_CORE || mode == MODE_VULKAN_VMA ||
        mode == MODE_FONT_AUDIO || mode == MODE_STB_SHADERS || minecraft_launch) {
        symbols_ok &= check_symbol("lwjgl", "JNI_OnLoad_lwjgl");
    }
    if (mode == MODE_VULKAN_VMA || minecraft_launch)
        symbols_ok &= check_symbol("lwjgl_vma", "JNI_OnLoad_lwjgl_vma");
    if (mode == MODE_FONT_AUDIO || minecraft_launch) {
        symbols_ok &= check_symbol("freetype", "FT_Init_FreeType") &&
                      check_symbol("openal", "alcOpenDevice");
    }
    if (mode == MODE_STB_SHADERS || minecraft_launch) {
        symbols_ok &= check_symbol("lwjgl_stb", "JNI_OnLoad_lwjgl_stb") &&
                      check_symbol("shaderc", "shaderc_compiler_initialize") &&
                      check_symbol("spirv-cross-c", "spvc_context_create");
    }
    if (!symbols_ok) {
        sc_log("STAGE resolver preflight failed; VM not started\n");
        launch_result.stage = "resolver-preflight-failed";
        goto done;
    }

    JsRuntimeInfo info = {0};
    rc = js_runtime_query("openjdk25", &info);
    sc_log("STAGE runtime query=%d available=%d JNI=%d version=%u\n",
           rc, info.available, info.standard_jni, info.java_major);
    if (rc != JS_OK || !info.available || !info.standard_jni || info.java_major != 25) {
        launch_result.stage = "runtime-query-failed";
        goto done;
    }

    unsigned long long attempt = (unsigned long long)armGetSystemTick();
    snprintf(vm_stdout, sizeof(vm_stdout), SC_LOGS "/switchcraft-java25-vm-%llu-stdout.log", attempt);
    snprintf(vm_stderr, sizeof(vm_stderr), SC_LOGS "/switchcraft-java25-vm-%llu-stderr.log", attempt);
    sc_log("STAGE VM output redirect stdout=%s stderr=%s\n", vm_stdout, vm_stderr);
    consoleUpdate(NULL);
    fflush(stdout);
    fflush(stderr);
    sc_log_console(false);
    FILE *probe_out = fopen(vm_stdout, "a");
    if (!probe_out) { sc_log_console(true); sc_log("VM stdout redirect failed\n"); goto done; }
    fclose(probe_out);
    FILE *probe_err = fopen(vm_stderr, "a");
    if (!probe_err) { sc_log_console(true); sc_log("VM stderr redirect failed\n"); goto done; }
    fclose(probe_err);
    if (!freopen(vm_stdout, "a", stdout)) {
        (void)freopen("/dev/null", "a", stdout);
        sc_log_console(true);
        sc_log("VM stdout freopen failed\n");
        goto done;
    }
    if (!freopen(vm_stderr, "a", stderr)) {
        (void)freopen("/dev/null", "a", stderr);
        sc_log_console(true);
        sc_log("VM stderr freopen failed\n");
        goto done;
    }
    if (setvbuf(stdout, NULL, _IOLBF, 0) || setvbuf(stderr, NULL, _IOLBF, 0)) {
        (void)freopen("/dev/null", "a", stdout);
        (void)freopen("/dev/null", "a", stderr);
        sc_log_console(true);
        sc_log("VM output buffering failed\n");
        goto done;
    }

    rc = threadCreate(&worker, run_vm, NULL, NULL, 4u * 1024u * 1024u, 0x2c, -2);
    sc_log("STAGE worker create Result=0x%x\n", rc);
    if (R_FAILED(rc)) goto done;
    sc_diag_stage(1);
    sc_console(false);
    rc = threadStart(&worker);
    sc_log("STAGE worker start Result=0x%x\n", rc);
    if (R_FAILED(rc)) {
        sc_console(true);
        threadClose(&worker);
        goto done;
    }
    rc = threadWaitForExit(&worker);
    sc_log("STAGE worker join Result=0x%x\n", rc);
    if (R_FAILED(rc)) {
        sc_log("Worker ownership retained until process exit\n");
        fflush(NULL);
        svcExitProcess();
    }
    sc_console(true);
    if (atomic_load_explicit(&finished, memory_order_acquire))
        sc_log("STAGE VM status=%d stage=%s\n", launch_status,
               launch_result.stage ? launch_result.stage : "unknown");
    else
        sc_log("Worker exited without publishing a result\n");
    threadClose(&worker);
    sc_diag_report();

done:
    fflush(NULL);
    if (is_autotest && cli_step) {
        u64 elapsed_ms = armTicksToNs(armGetSystemTick() - attempt_start_tick) / 1000000ull;
        char detail[256] = {0};
        bool ok = sc_autotest_evaluate_output(cli_step, launch_status, vm_stdout,
                                              detail, sizeof(detail));
        ScAutoTestNext next = {0};
        if (sc_autotest_record_and_advance(SC_ROOT, cli_step, ok, elapsed_ms,
                                           detail, vm_stdout, vm_stderr, &next)) {
            sc_chain_args(next.target_nro, next.next_args);
        } else {
            sc_chain_args("minecraft-launcher", "--autotest-done");
        }
        sc_exit();
        svcExitProcess();
    }
    sc_result_review(launch_status,
                     launch_result.stage ? launch_result.stage : "preflight-or-worker-failed",
                     vm_stdout, vm_stderr);
    sc_log("Closing application process after result review.\n");
    fflush(NULL);
    sc_exit();
    svcExitProcess();
}
