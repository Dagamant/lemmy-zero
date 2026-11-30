/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "app.h"

#include "application_config.h"
#include "asset_manager.h"
#include "help_popup.h"
#include "logger.h"
#include "linux_input.h"
#include "screenshot_service.h"
#include "navigator.h"
#include "styles.h"
#include "ui_dispatcher.h"
#include "base_viewmodel.h"
#include "theme.h"
#include "toast.h"

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>

#if USE_DESKTOP
#include "desktop_simulator_frame.h"
#endif

#if !USE_DESKTOP
#if APP_USE_DRM
#include "src/drivers/display/drm/lv_linux_drm.h"
#else
#include "src/drivers/display/fb/lv_linux_fbdev.h"
#endif
#endif

#ifndef APP_FRAMEBUFFER_DEVICE
#define APP_FRAMEBUFFER_DEVICE "/dev/fb0"
#endif

#ifndef APP_DRM_DEVICE
#define APP_DRM_DEVICE "/dev/dri/card0"
#endif

#ifndef APP_DRM_CONNECTOR_ID
#define APP_DRM_CONNECTOR_ID -1
#endif

#ifndef APP_CONFIG_FILE
#define APP_CONFIG_FILE "lemmy-zero.conf"
#endif

namespace app {
namespace {

void quit_requested_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* running = static_cast<bool*>(lv_observer_get_user_data(observer));
    if (running && lv_subject_get_int(subject)) {
        *running = false;
    }
}

std::string writable_config_path() {
    if (const char* xdg_config_home = std::getenv("XDG_CONFIG_HOME")) {
        const std::filesystem::path root(xdg_config_home);
        if (!root.empty() && root.is_absolute()) {
            return (root / "lemmy-zero" / "lemmy-zero.conf").string();
        }
    }
    if (const char* home = std::getenv("HOME")) {
        const std::filesystem::path root(home);
        if (!root.empty() && root.is_absolute()) {
            return (root / ".config" / "lemmy-zero" / "lemmy-zero.conf").string();
        }
    }
    return APP_CONFIG_FILE;
}

struct SettingsPersistence {
    std::string config_path;
    viewmodel::BaseViewModel* view_model;
    bool last_dark_mode;

    void save() const {
        std::string error;
        if (save_application_config(config_path, view_model->settings(), error)) {
            LOG_INFO("saved config: {}", config_path);
        } else {
            LOG_WARN("failed to save config {}: {}", config_path, error);
        }
    }
};

void dark_mode_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* persistence = static_cast<SettingsPersistence*>(lv_observer_get_user_data(observer));
    if (!persistence) {
        return;
    }
    const bool dark_mode = lv_subject_get_int(subject) != 0;
    if (dark_mode == persistence->last_dark_mode) {
        return;
    }
    persistence->last_dark_mode = dark_mode;
    view::Styles::get().apply_palette(dark_mode);
    persistence->save();
}

view::widgets::ToastTone toast_tone(screen::ToastKind kind) {
    switch (kind) {
        case screen::ToastKind::Success: return view::widgets::ToastTone::Success;
        case screen::ToastKind::Warning: return view::widgets::ToastTone::Warning;
        case screen::ToastKind::Error: return view::widgets::ToastTone::Error;
        case screen::ToastKind::Info: break;
    }
    return view::widgets::ToastTone::Default;
}

// Global keys (screenshot, help, Esc/exit), then everything else goes to the
// top screen through the navigator.
class ShortcutController {
public:
    ShortcutController(viewmodel::BaseViewModel& view_model, AssetManager& assets)
        : view_model_(view_model),
          toast_(std::make_unique<view::widgets::Toast>(lv_layer_top(), view_model, assets)),
          help_popup_(std::make_unique<view::widgets::HelpPopup>(lv_layer_top(), view_model, assets)) {
        toast_->build();
        help_popup_->build();
        platform::set_global_key_listener(global_key_listener, this);
        platform::set_key_release_listener(key_release_listener, this);
    }

    ~ShortcutController() {
        platform::clear_key_release_listener(key_release_listener, this);
        platform::clear_global_key_listener(global_key_listener, this);
    }

    void set_navigator(Navigator* navigator) { navigator_ = navigator; }

    void toast(const std::string& message, screen::ToastKind kind) {
        toast_->show(message, toast_tone(kind), kind == screen::ToastKind::Error ? 4000 : 0);
    }

private:
    void toggle_help() {
        toast_->hide();
        if (help_popup_->visible()) {
            help_popup_->hide();
            return;
        }
        auto* screen = navigator_ ? navigator_->top() : nullptr;
        if (screen) {
            help_popup_->show(screen->help_badge(), screen->help_rows());
        }
    }

    bool handle_key(uint32_t key, bool long_pressed) {
        if (key == platform::kKeyPrintScreen) {
            if (!long_pressed) {
                const auto result = platform::screenshot::capture_active_screen();
                if (result.success) {
                    LOG_INFO("screenshot saved: {}", result.path);
                    toast_->show_highlighted("Saved to ",
                                             result.path,
                                             "",
                                             view::widgets::ToastTone::Success,
                                             5200,
                                             true);
                }
                else {
                    LOG_WARN("screenshot failed: {}", result.error);
                    toast_->show("Screenshot failed: " + result.error,
                                 view::widgets::ToastTone::Error,
                                 3200);
                }
            }
            return true;
        }

        if (key == platform::kKeyHelp) {
            if (!long_pressed) toggle_help();
            return true;
        }

        if (help_popup_->visible()) {
            if ((key == LV_KEY_ESC || key == '?') && !long_pressed) {
                help_popup_->hide();
            }
            return true;
        }

        if (key == LV_KEY_ESC) {
            if (long_pressed) {
                if (exit_key_pressed_ == key && exit_armed_) {
                    toast_->hide();
                    view_model_.request_quit();
                }
                return true;
            }
            exit_key_pressed_ = key;
            exit_armed_ = false;
            // Screens get Esc first (to close a picker), then it means back.
            if (navigator_ && navigator_->handle_key(key)) {
                return true;
            }
            if (navigator_ && navigator_->depth() > 1) {
                navigator_->pop();
                return true;
            }
            exit_armed_ = true;
            toast_->show_persistent_highlighted("Hold ",
                                                "ESC",
                                                " to exit",
                                                view::widgets::ToastTone::Warning);
            return true;
        }

        if (long_pressed || !navigator_) {
            return false;
        }
        key = map_letter_arrows(key);
        if (navigator_->handle_key(key)) {
            return true;
        }
        if (key == '?') {
            toggle_help();
            return true;
        }
        if (key == LV_KEY_LEFT && navigator_->depth() > 1) {
            navigator_->pop();
            return true;
        }
        return false;
    }

    // Outside text entry, the arrow keys printed on the keyboard work without
    // Fn: f = up, x = down, z = left, c = right.
    uint32_t map_letter_arrows(uint32_t key) const {
        auto* screen = navigator_ ? navigator_->top() : nullptr;
        if (!screen || screen->accepts_text()) {
            return key;
        }
        switch (key) {
            case 'f': return LV_KEY_UP;
            case 'x': return LV_KEY_DOWN;
            case 'z': return LV_KEY_LEFT;
            case 'c': return LV_KEY_RIGHT;
            default: return key;
        }
    }

    void handle_release(uint32_t key) {
        if (key != exit_key_pressed_) {
            return;
        }
        if (exit_armed_) {
            toast_->hide();
        }
        exit_key_pressed_ = 0;
        exit_armed_ = false;
    }

    static bool global_key_listener(uint32_t key,
                                    const char*,
                                    bool long_pressed,
                                    void* user_data) {
        auto* controller = static_cast<ShortcutController*>(user_data);
        return controller && controller->handle_key(key, long_pressed);
    }

    static void key_release_listener(uint32_t key, const char*, void* user_data) {
        auto* controller = static_cast<ShortcutController*>(user_data);
        if (controller) {
            controller->handle_release(key);
        }
    }

    viewmodel::BaseViewModel& view_model_;
    std::unique_ptr<view::widgets::Toast> toast_;
    std::unique_ptr<view::widgets::HelpPopup> help_popup_;
    Navigator* navigator_{nullptr};
    uint32_t exit_key_pressed_{0};
    bool exit_armed_{false};
};

#if !USE_DESKTOP
lv_display_t* init_device_display() {
#if APP_USE_DRM
    auto* display = lv_linux_drm_create();
    if (!display) {
        return nullptr;
    }

    if (lv_linux_drm_set_file(display, APP_DRM_DEVICE, APP_DRM_CONNECTOR_ID) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }

    platform::init_key_input(display);
    return display;
#else
    auto* display = lv_linux_fbdev_create();
    if (!display) {
        return nullptr;
    }

    if (lv_linux_fbdev_set_file(display, APP_FRAMEBUFFER_DEVICE) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }

    platform::init_key_input(display);
    return display;
#endif
}
#endif

} // namespace

int Application::run() {
    logger::Logger::init();
    logger::Logger::set_tag("lemmy-zero");

    lv_init();

    AssetManager assets;
    for (const auto& root : assets.roots()) {
        LOG_INFO("asset root: {}", root.string());
    }

    viewmodel::BaseViewModel view_model;
    const std::string user_config_path = writable_config_path();
    std::string loaded_config_path = APP_CONFIG_FILE;
    if (user_config_path != APP_CONFIG_FILE) {
        std::error_code filesystem_error;
        if (std::filesystem::is_regular_file(user_config_path, filesystem_error)) {
            loaded_config_path = user_config_path;
        }
    }

    std::string config_error;
    if (load_application_config(loaded_config_path, view_model.settings(), config_error)) {
        view_model.set_dark_mode(view_model.settings().dark_mode);
        LOG_INFO("loaded config: {} (instance={})",
                 loaded_config_path,
                 view_model.settings().instance_url.empty() ? "<none>"
                                                            : view_model.settings().instance_url);
    } else {
        LOG_WARN("failed to load config {}: {}; using defaults", loaded_config_path, config_error);
    }
    // LEMMY_ZERO_INSTANCE overrides the saved instance (handy for testing).
    if (const char* instance = std::getenv("LEMMY_ZERO_INSTANCE")) {
        view_model.settings().instance_url = instance;
    }

#if USE_DESKTOP
    DesktopSimulatorFrame simulator_frame(assets);
    auto* display = simulator_frame.display();
#else
    auto* display = init_device_display();
#endif
    if (!display) {
        LOG_ERROR("failed to initialize display");
        return 1;
    }

    auto* standard_font = assets.load_standard_font(14);
    view::apply_lvgl_theme(display,
                           view_model.is_dark_mode(),
                           standard_font ? standard_font : LV_FONT_DEFAULT);

#if USE_DESKTOP
    simulator_frame.bind_dark_mode(view_model.dark_mode_subject());
#endif

    view::Styles::get().init(assets, view_model.is_dark_mode());

    SettingsPersistence persistence{user_config_path, &view_model, view_model.is_dark_mode()};
    auto* theme_observer = lv_subject_add_observer(view_model.dark_mode_subject(),
                                                   dark_mode_observer,
                                                   &persistence);

    UiDispatcher dispatcher;
    ShortcutController shortcuts(view_model, assets);
    Navigator navigator(
        view_model,
        assets,
        dispatcher,
        [&shortcuts](const std::string& message, screen::ToastKind kind) {
            shortcuts.toast(message, kind);
        },
        [&persistence] { persistence.save(); },
        AccountStore((std::filesystem::path(user_config_path).parent_path() / "account.conf").string()));
    shortcuts.set_navigator(&navigator);
    navigator.start();

    bool running = true;
    auto* quit_observer = lv_subject_add_observer(view_model.quit_requested_subject(),
                                                  quit_requested_observer,
                                                  &running);

    LOG_INFO("LVGL app started at {}x{}", lv_display_get_horizontal_resolution(display),
             lv_display_get_vertical_resolution(display));
    while (running
#if USE_DESKTOP
           && simulator_frame.process_events()
#endif
    ) {
        lv_timer_handler();
        lv_delay_ms(5);
    }

    if (quit_observer) {
        lv_observer_remove(quit_observer);
    }
    if (theme_observer) {
        lv_observer_remove(theme_observer);
    }
    shortcuts.set_navigator(nullptr);

    return 0;
}

} // namespace app
