/*
 * SPDX-License-Identifier: MIT
 *
 * Private messages with one person, oldest first, and a reply box (r).
 * Opening it marks their unread messages read.
 */

#pragma once

#include "base_screen.h"
#include "selectable_list.h"

#include <memory>
#include <string>
#include <vector>

namespace screen {

class ConversationScreen : public BaseScreen {
public:
    ConversationScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets,
                       lemmy::Person other);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override { return "MESSAGES"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void reload();
    void load_page(int page);
    void show();
    void mark_received_read();
    void write();

    lemmy::Person other_;
    std::unique_ptr<view::widgets::SelectableList> list_;
    std::vector<lemmy::InboxItem> messages_;
    bool loading_{false};
    unsigned generation_{0};
};

} // namespace screen
