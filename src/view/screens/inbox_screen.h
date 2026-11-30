/*
 * SPDX-License-Identifier: MIT
 *
 * The logged-in user's inbox: replies to their posts and comments,
 * mentions, and private messages, newest first in one list.
 */

#pragma once

#include "base_screen.h"
#include "picker_popup.h"
#include "selectable_list.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace screen {

class InboxScreen : public BaseScreen {
public:
    InboxScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override { return "INBOX"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    enum class Filter { All, Replies, Mentions, Messages };

    struct Row {
        size_t item{};               // index into items_
        lv_obj_t* header{nullptr};
    };

    void build_content(lv_obj_t* content) override;
    void reload();
    void load_more();
    void fetch(lemmy::InboxKind kind, int page);
    void loaded();
    void show();
    void update_header(size_t row);
    bool wants(lemmy::InboxKind kind) const;
    const lemmy::InboxItem* selected_item() const;
    int selected_index() const;  // into items_, or -1

    void open_selected();
    void reply_to_selected();
    void vote_selected(int direction);
    void set_read(size_t index, bool read);
    void mark_all_read();
    void pick_filter();

    std::unique_ptr<view::widgets::SelectableList> list_;
    view::widgets::PickerPopup picker_;
    std::vector<lemmy::InboxItem> items_;
    std::vector<Row> rows_;          // parallel to list items (minus a trailing "load more")
    bool load_more_row_{false};
    std::array<int, 3> next_page_{};
    std::array<bool, 3> has_more_{};
    int pending_{0};
    unsigned generation_{0};
    Filter filter_{Filter::All};
    bool unread_only_{false};
};

} // namespace screen
