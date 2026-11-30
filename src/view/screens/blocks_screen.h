/*
 * SPDX-License-Identifier: MIT
 *
 * Blocked users, communities and instances; Enter or Del unblocks.
 */

#pragma once

#include "base_screen.h"
#include "picker_popup.h"
#include "selectable_list.h"

#include <memory>
#include <string>
#include <vector>

namespace screen {

class BlocksScreen : public BaseScreen {
public:
    BlocksScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool handle_key(uint32_t key) override;
    std::string title() const override { return "Blocked"; }
    std::string help_badge() const override { return "BLOCKS"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    struct Row {
        enum class Kind { Heading, Person, Community, Instance } kind;
        size_t index{};
    };

    void build_content(lv_obj_t* content) override;
    void rebuild();
    void unblock_selected();

    std::unique_ptr<view::widgets::SelectableList> list_;
    view::widgets::PickerPopup picker_;
    std::vector<Row> rows_;
    bool busy_{false};
};

} // namespace screen
