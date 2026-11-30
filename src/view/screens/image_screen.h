/*
 * SPDX-License-Identifier: MIT
 *
 * Full-screen image viewer. Starts fitted to the screen; Enter switches to
 * full width, where tall images scroll with up/down.
 */

#pragma once

#include "base_screen.h"

#include <string>
#include <vector>

namespace screen {

class ImageScreen : public BaseScreen {
public:
    // `urls` are tried in order until one loads.
    ImageScreen(Host& host,
                viewmodel::BaseViewModel& view_model,
                app::AssetManager& assets,
                std::string caption,
                std::vector<std::string> urls);

    std::string title() const override;
    std::string help_badge() const override { return "IMAGE"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;
    bool handle_key(uint32_t key) override;

private:
    void build_content(lv_obj_t* content) override;
    void show();
    void scroll_by(int dy);

    std::string caption_;
    std::vector<std::string> urls_;
    bool full_width_{false};
    lv_obj_t* scroller_{nullptr};
};

} // namespace screen
