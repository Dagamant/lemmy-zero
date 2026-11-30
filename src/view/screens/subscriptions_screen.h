/*
 * SPDX-License-Identifier: MIT
 *
 * The logged-in user's communities, alphabetically. Enter opens one; m
 * leaves (or rejoins) it.
 */

#pragma once

#include "base_screen.h"
#include "selectable_list.h"

#include <memory>
#include <string>
#include <vector>

namespace screen {

class SubscriptionsScreen : public BaseScreen {
public:
    SubscriptionsScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override { return "COMMUNITIES"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void load_page(int page);
    void show_all();
    void update_row(size_t index);
    void toggle_selected();

    std::unique_ptr<view::widgets::SelectableList> list_;
    std::vector<lemmy::Community> communities_;
    std::vector<lv_obj_t*> labels_;
    bool loading_{false};
};

} // namespace screen
