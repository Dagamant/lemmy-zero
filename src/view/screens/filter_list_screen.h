/*
 * SPDX-License-Identifier: MIT
 *
 * Edits one of the feed filter lists (keywords or websites).
 */

#pragma once

#include "base_screen.h"
#include "selectable_list.h"

#include <memory>
#include <string>
#include <vector>

namespace screen {

class FilterListScreen : public BaseScreen {
public:
    enum class Kind { Keywords, Sites };

    FilterListScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets, Kind kind);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override { return "FILTERS"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void rebuild(int select);
    void add();
    void remove_selected();
    std::vector<std::string>& entries();

    Kind kind_;
    std::unique_ptr<view::widgets::SelectableList> list_;
};

} // namespace screen
