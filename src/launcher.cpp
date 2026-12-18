#include "install.hpp"
#include "launcher_controller.hpp"
#include "launcher_jobs.hpp"
#include "launcher_session.hpp"
#include "launcher_ui.hpp"
#include "platform.h"
#include "prism_metadata.hpp"
#include "switchcraft/minecraft_launch.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <javaswitch/runtime.h>

namespace {
using namespace sc;
using namespace sc::ui;

constexpr int W = 1280, H = 720;

std::string keyboard(const std::string &heading, const std::string &initial, unsigned limit) {
    SwkbdConfig k{};
    Result rc = swkbdCreate(&k, 0);
    if (R_FAILED(rc))
        throw std::runtime_error("System keyboard unavailable: " + std::to_string(rc));
    swkbdConfigMakePresetDefault(&k);
    swkbdConfigSetHeaderText(&k, heading.c_str());
    swkbdConfigSetInitialText(&k, initial.c_str());
    swkbdConfigSetStringLenMax(&k, limit);
    char value[1024]{};
    rc = swkbdShow(&k, value, sizeof(value));
    swkbdClose(&k);
    return R_SUCCEEDED(rc) ? std::string(value) : initial;
}

bool detect_system_chinese() {
    bool is_zh = true;
    if (R_SUCCEEDED(setInitialize())) {
        u64 code = 0;
        if (R_SUCCEEDED(setGetSystemLanguage(&code))) {
            SetLanguage lang = SetLanguage_ENUS;
            if (R_SUCCEEDED(setMakeLanguage(code, &lang))) {
                is_zh = (lang == SetLanguage_ZHCN || lang == SetLanguage_ZHTW ||
                         lang == SetLanguage_ZHHANS || lang == SetLanguage_ZHHANT);
            }
        }
        setExit();
    }
    return is_zh;
}

void dispatch_hitbox(LauncherSession &app, const HitBox &hb) {
    auto &v = app.view;
    switch (hb.kind) {
    case HitKind::Tab:
        v.page = Page(hb.index);
        v.sidebar_cursor = unsigned(hb.index);
        v.focus = FocusZone::Content;
        v.cursor = 0;
        v.notice.clear();
        if (v.page == Page::Logs)
            app.input(Input::SelectLogSource, int(v.log_source));
        break;
    case HitKind::Row:
        if (v.page == Page::Instances) {
            if (v.cursor == unsigned(hb.index) && v.selected_instance == unsigned(hb.index))
                app.input(Input::Confirm);
            else
                app.input(Input::FocusRow, hb.index);
        } else if (v.page == Page::TestCenter) {
            if (v.cursor == unsigned(hb.index))
                app.input(Input::RunSingleTest, hb.index);
            else
                app.input(Input::FocusRow, hb.index);
        } else {
            if (v.cursor == unsigned(hb.index))
                app.input(Input::Confirm);
            else
                app.input(Input::FocusRow, hb.index);
        }
        break;
    case HitKind::InspectorAction:
        app.input(Input::InspectorAction, hb.index);
        break;
    case HitKind::FooterBack:
        app.input(Input::Back);
        break;
    case HitKind::FooterConfirm:
        app.input(Input::Confirm);
        break;
    case HitKind::FooterX:
    case HitKind::EmptyCreate:
        app.input(Input::NewInstance);
        break;
    case HitKind::FooterY:
        app.input(Input::Refresh);
        break;
    case HitKind::FooterClose:
        app.exit_when_idle = true;
        app.input(Input::Close);
        break;
    case HitKind::TaskPill:
        app.input(Input::OpenTransfers);
        break;
    case HitKind::RunAllTests:
        app.input(Input::RunAllTests);
        break;
    case HitKind::ResumeTests:
        app.input(Input::ResumeTests);
        break;
    case HitKind::ResetTests:
        app.input(Input::ResetTests);
        break;
    case HitKind::ToggleLanServer:
        app.input(Input::ToggleLanServer);
        break;
    case HitKind::LogSource:
        app.input(Input::SelectLogSource, hb.index);
        break;
    case HitKind::LogScrollUp:
        app.input(Input::LogScrollDelta, -5);
        break;
    case HitKind::LogScrollDown:
        app.input(Input::LogScrollDelta, 5);
        break;
    case HitKind::VersionFilter:
        app.input(Input::SetVersionFilter, hb.index);
        break;
    case HitKind::ModalCancel:
        app.input(Input::FocusRow, 0);
        app.input(Input::Confirm);
        break;
    case HitKind::ModalConfirm:
        app.input(Input::FocusRow, 1);
        app.input(Input::Confirm);
        break;
    case HitKind::None:
        break;
    }
}

} // namespace

int main(int argc, char **argv) {
    sc_init("minecraft-launcher");
    sc_mkdirs(SC_ROOT "/config");

    Result rc = plInitialize(PlServiceType_User);
    PlFontData font_std{}, font_sc{}, font_tc{};
    bool pl_ready = R_SUCCEEDED(rc);
    std::vector<uint32_t> pixels(W * H);
    sc::ui::Canvas canvas(W, H, W, pixels.data());
    if (pl_ready) {
        if (R_SUCCEEDED(plGetSharedFontByType(&font_std, PlSharedFontType_Standard)))
            canvas.set_font(static_cast<const uint8_t *>(font_std.address), font_std.size);
        if (R_SUCCEEDED(plGetSharedFontByType(&font_sc, PlSharedFontType_ChineseSimplified)))
            canvas.add_font(static_cast<const uint8_t *>(font_sc.address), font_sc.size);
        if (R_SUCCEEDED(plGetSharedFontByType(&font_tc, PlSharedFontType_ChineseTraditional)))
            canvas.add_font(static_cast<const uint8_t *>(font_tc.address), font_tc.size);
    }

    sc_console(false);
    Framebuffer fb{};
    rc = framebufferCreate(&fb, nwindowGetDefault(), W, H, PIXEL_FORMAT_RGBA_8888, 2);
    bool fb_ready = R_SUCCEEDED(rc);
    if (fb_ready)
        rc = framebufferMakeLinear(&fb);
    if (R_FAILED(rc)) {
        if (fb_ready)
            framebufferClose(&fb);
        canvas.clear_font();
        if (pl_ready)
            plExit();
        sc_console(true);
        sc_log("Launcher framebuffer failed Result=0x%x; closing cleanly\n", rc);
        sc_exit();
        return 1;
    }
    hidInitializeTouchScreen();

    LauncherServices services;
    services.keyboard = keyboard;
    services.log = [](const std::string &message) { sc_log("%s\n", message.c_str()); };
    services.network_begin = []() {
        Result result = socketInitializeDefault();
        sc_log("socketInitializeDefault Result=0x%x\n", result);
        if (R_FAILED(result))
            throw std::runtime_error("Network service unavailable: " + std::to_string(result));
    };
    services.network_end = []() { socketExit(); };
    services.system_dark = true;
    services.system_zh = detect_system_chinese();
    services.sd_root = "sdmc:";
    if (R_SUCCEEDED(setsysInitialize())) {
        ColorSetId theme{};
        if (R_SUCCEEDED(setsysGetColorSetId(&theme)))
            services.system_dark = (theme == ColorSetId_Dark);
        setsysExit();
    }

    LauncherSession app(SC_ROOT, std::move(services));
    auto &view = app.view;
    view.applet_restricted = (appletGetAppletType() != AppletType_Application);
    try {
        app.initialize();
    } catch (const std::exception &e) {
        view.notice = e.what();
        sc_log("Launcher startup: %s\n", e.what());
    }

    for (int i = 1; i < argc; ++i) {
        if (argv[i] && std::strcmp(argv[i], "--autotest-done") == 0) {
            view.page = Page::TestCenter;
            view.sidebar_cursor = 2;
            view.focus = FocusZone::Content;
            view.notice = trs(view.lang,
                              "自动化实机测试队列已结束：通过 " +
                                  std::to_string(view.autotest.passed_count) + " / " +
                                  std::to_string(view.autotest.steps.size()),
                              "AutoTest complete: " +
                                  std::to_string(view.autotest.passed_count) + " / " +
                                  std::to_string(view.autotest.steps.size()) + " passed");
        }
    }

    bool dirty = true, touched = false;
    int pending_presents = 2;
    u64 keys = 0, last_dir = 0;
    uint64_t repeat_at = 0;
    int minute = -1;

    while (!app.close_requested) {
        keys = 0;
        bool keep = sc_frame(&keys);
        if (!keep) {
            if (view.transfer.active) {
                app.exit_when_idle = true;
                app.input(Input::Close);
            } else {
                break;
            }
        }
        try {
            if (app.poll())
                dirty = true;
        } catch (const std::exception &e) {
            view.notice = e.what();
            sc_log("Task update: %s\n", e.what());
            dirty = true;
        }
        if (app.exit_when_idle && !view.transfer.active)
            break;

        auto now = std::time(nullptr);
        std::tm *clock = std::localtime(&now);
        if (clock && clock->tm_min != minute) {
            char text[16];
            std::strftime(text, sizeof(text), "%H:%M", clock);
            view.clock = text;
            minute = clock->tm_min;
            dirty = true;
        }

        uint64_t ms = armTicksToNs(armGetSystemTick()) / 1000000;
        u64 direction = sc_buttons_held() &
                        (HidNpadButton_AnyUp | HidNpadButton_AnyDown |
                         HidNpadButton_AnyLeft | HidNpadButton_AnyRight);
        if (direction != last_dir) {
            repeat_at = ms + 380;
            last_dir = direction;
        } else if (direction && ms >= repeat_at) {
            keys |= direction;
            repeat_at = ms + 95;
        }

        try {
            if (keys)
                dirty = true;
            if (keys & HidNpadButton_L)
                app.input(Input::PreviousTab);
            if (keys & HidNpadButton_R)
                app.input(Input::NextTab);
            if (keys & HidNpadButton_B)
                app.input(Input::Back);
            if (keys & HidNpadButton_AnyDown)
                app.input(Input::Down);
            if (keys & HidNpadButton_AnyUp)
                app.input(Input::Up);
            if (keys & HidNpadButton_AnyRight)
                app.input(Input::Right);
            if (keys & HidNpadButton_AnyLeft)
                app.input(Input::Left);
            if (keys & HidNpadButton_X) {
                if (view.page == Page::TestCenter)
                    app.input(Input::RunAllTests);
                else if (view.page == Page::Instances || view.page == Page::Versions)
                    app.input(Input::NewInstance);
            }
            if (keys & HidNpadButton_Y) {
                if (view.page == Page::Versions)
                    app.input(Input::Refresh);
                else if (view.page == Page::TestCenter)
                    app.input(Input::ResumeTests);
                else if (view.page == Page::Logs)
                    app.input(Input::ToggleLanServer);
            }
            if (keys & HidNpadButton_A)
                app.input(Input::Confirm);

            HidTouchScreenState touch{};
            hidGetTouchScreenStates(&touch, 1);
            if (touch.count && !touched) {
                HitBox hb = launcher_hit_box(view, touch.touches[0].x, touch.touches[0].y);
                if (hb.kind != HitKind::None) {
                    dispatch_hitbox(app, hb);
                    dirty = true;
                }
            }
            touched = touch.count != 0;
        } catch (const std::exception &e) {
            view.notice = e.what();
            sc_log("Launcher action: %s\n", e.what());
            dirty = true;
        }

        if (!app.chain.empty()) {
            const bool demo_launch = (app.chain == "switchcraft-java25" && app.chain_args.empty());
            if (sc_chain_args(app.chain.c_str(),
                              app.chain_args.empty() ? nullptr : app.chain_args.c_str())) {
                break;
            }
            if (demo_launch)
                sc_minecraft_launch_discard(SC_ROOT);
            app.chain.clear();
            app.chain_args.clear();
            view.notice = tr(view.lang, "目标组件 NRO 无法打开，请检查 SD 卡文件。",
                             "Target NRO could not be opened. Check SD files.");
            dirty = true;
        }

        if (dirty) {
            draw_launcher(canvas, view);
            dirty = false;
            pending_presents = 2;
        }
        if (pending_presents > 0) {
            u32 stride = 0;
            void *out = framebufferBegin(&fb, &stride);
            if (out) {
                if (stride == static_cast<u32>(W * sizeof(uint32_t))) {
                    std::memcpy(out, pixels.data(), static_cast<size_t>(W) * H * sizeof(uint32_t));
                } else {
                    for (int y = 0; y < H; y++)
                        std::memcpy(static_cast<uint8_t *>(out) + y * stride,
                                    pixels.data() + y * W, W * sizeof(uint32_t));
                }
            }
            framebufferEnd(&fb);
            --pending_presents;
        } else {
            svcSleepThread(16000000ULL);
        }
    }

    try {
        app.finish();
    } catch (const std::exception &e) {
        sc_log("Worker shutdown failed: %s\n", e.what());
        svcExitProcess();
    }
    framebufferClose(&fb);
    canvas.clear_font();
    if (pl_ready)
        plExit();
    sc_exit();
    return 0;
}
