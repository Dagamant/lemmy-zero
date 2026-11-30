/*
 * SPDX-License-Identifier: MIT
 *
 * One post: title, link, body, then its comment tree.
 */

#pragma once

#include "base_screen.h"
#include "post_actions.h"
#include "comment_tree.h"
#include "picker_popup.h"
#include "selectable_list.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace screen {

class PostScreen : public BaseScreen {
public:
    PostScreen(Host& host,
               viewmodel::BaseViewModel& view_model,
               app::AssetManager& assets,
               lemmy::Post post,
               actions::ApplyPost on_post_changed = nullptr);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override { return "POST"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    // What each list item after the header represents.
    struct Row {
        enum class Kind { Comment, MoreReplies, LoadMore, Message } kind;
        int64_t comment_id{};
        lv_obj_t* header{nullptr};  // comment rows: the author/score line
    };

    void build_content(lv_obj_t* content) override;
    void build_header();
    void reload_comments();
    void load_comment_page();
    void load_replies(int64_t parent_id);
    void rebuild_rows(std::optional<int64_t> keep_selected);
    // Builds LVGL items for the next `count` comment rows (rendering a few
    // hundred comments at once is too slow on the device).
    void render_more(size_t count);
    void render_trailing_rows();
    void add_message_row(const std::string& message);
    void activate_selected();
    void load_inline_image();
    void open_image();
    void toggle_selected();
    void pick_sort();
    void vote_selected(int direction);
    void save_selected();
    void apply_post(const lemmy::Post& post);
    void apply_comment(const lemmy::Comment& comment);
    std::string post_stats() const;
    // Writing (M3).
    const lemmy::Comment* selected_comment() const;
    void reply_to_selected();
    void open_actions_menu();
    void edit_comment(const lemmy::Comment& comment);
    void delete_comment(const lemmy::Comment& comment);
    void edit_post();
    void delete_post();
    void rebuild_all();

    lemmy::Post post_;
    actions::ApplyPost on_post_changed_;
    lv_obj_t* stats_label_{nullptr};
    lemmy::CommentSort sort_;
    std::unique_ptr<view::widgets::SelectableList> list_;
    lv_obj_t* image_box_{nullptr};  // inside the header item, if the post has an image
    bool image_requested_{false};
    view::widgets::PickerPopup picker_;
    lemmy::CommentTree tree_;
    std::vector<lemmy::CommentRow> all_rows_;  // display order, from tree_
    size_t rendered_{0};               // how many of all_rows_ have items
    std::vector<Row> rows_;            // parallel to list items 1..n
    int next_page_{1};
    bool has_more_pages_{false};
    bool loading_{false};
    std::string message_;              // loading / error text shown under the header
    unsigned generation_{0};
};

} // namespace screen
