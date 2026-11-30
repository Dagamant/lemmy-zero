/*
 * SPDX-License-Identifier: MIT
 *
 * App settings: theme, start feed and sorts, NSFW handling, read posts,
 * keyword and website filters, and blocks. Enter changes the selected one.
 */

#pragma once

#include "base_screen.h"
#include "picker_popup.h"
#include "selectable_list.h"

#include <memory>
#include <string>
#include <vector>

namespace screen {

class SettingsScreen : public BaseScreen {
public:
    SettingsScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool handle_key(uint32_t key) override;
    std::string title() const override { return "Settings"; }
    std::string help_badge() const override { return "SETTINGS"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;
    void on_shown() override;

private:
    enum class Item { Theme, Feed, Sort, CommentSort, Nsfw, HideRead, Keywords, Sites, Blocks, About };

    void build_content(lv_obj_t* content) override;
    void rebuild();
    std::string value_of(Item item);
    void activate(Item item);
    void changed();

    std::unique_ptr<view::widgets::SelectableList> list_;
    view::widgets::PickerPopup picker_;
    std::vector<Item> items_;
    std::vector<lv_obj_t*> values_;
};

} // namespace screen
