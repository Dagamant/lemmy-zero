/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_viewmodel.h"
#include "help_popup.h"
#include "host.h"
#include "titlebar.h"
#include "lvgl.h"

#include <memory>
#include <string>
#include <vector>

namespace app {
class AssetManager;
}

namespace screen {

// A full-screen page: title bar, content area and a one-line key hint footer.
// Screens receive keys through handle_key() from app::Navigator.
class BaseScreen {
public:
    BaseScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    virtual ~BaseScreen();

    BaseScreen(const BaseScreen&) = delete;
    BaseScreen& operator=(const BaseScreen&) = delete;

    void init();
    lv_obj_t* root() const;

    // Returns true if the key was used. Esc that isn't consumed goes back.
    virtual bool handle_key(uint32_t key) { (void)key; return false; }
    // Text shown in the title bar while this screen is on top.
    virtual std::string title() const = 0;
    // Short name for the help popup badge, and its rows.
    virtual std::string help_badge() const { return ""; }
    virtual std::vector<view::widgets::HelpRow> help_rows() const { return {}; }
    // True while the screen takes typed text; otherwise plain f/x/z/c are
    // treated as arrow keys (the CardputerZero has no dedicated arrows).
    virtual bool accepts_text() const { return false; }
    // Called each time the screen becomes the top screen.
    virtual void on_shown() {}
    // Pushes title() to the title bar.
    void refresh_title();

protected:
    virtual void build_content(lv_obj_t* content) = 0;

    Host& host() { return host_; }
    viewmodel::BaseViewModel& view_model();
    app::AssetManager& assets();
    lv_obj_t* content() const { return content_; }

    void set_footer(const std::string& hints);
    // Centered message over the content (loading, empty, error). Empty hides it.
    void set_status(const std::string& message, bool error = false);

    // Wraps a callback so it is dropped if this screen was destroyed before
    // the network result arrived.
    template <typename F>
    auto guarded(F callback) {
        std::weak_ptr<bool> alive = alive_;
        return [alive, callback = std::move(callback)](auto&&... args) mutable {
            if (alive.expired()) return;
            callback(std::forward<decltype(args)>(args)...);
        };
    }

private:
    Host& host_;
    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    lv_obj_t* root_{nullptr};
    lv_obj_t* content_{nullptr};
    lv_obj_t* footer_{nullptr};
    lv_obj_t* status_{nullptr};
    std::unique_ptr<view::widgets::TitleBar> title_bar_;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace screen
