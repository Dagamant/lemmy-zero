/*
 * SPDX-License-Identifier: MIT
 *
 * A list of posts: the main feed (Subscribed / Local / All), one community,
 * or the logged-in user's saved posts.
 */

#pragma once

#include "base_screen.h"
#include "picker_popup.h"
#include "selectable_list.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace screen {

class FeedScreen : public BaseScreen {
public:
    // Main feed (uses and saves the feed/sort settings).
    FeedScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    // A single community's feed.
    FeedScreen(Host& host,
               viewmodel::BaseViewModel& view_model,
               app::AssetManager& assets,
               lemmy::Community community);
    // The logged-in user's saved posts.
    static std::unique_ptr<FeedScreen> saved(Host& host,
                                             viewmodel::BaseViewModel& view_model,
                                             app::AssetManager& assets);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override;
    std::vector<view::widgets::HelpRow> help_rows() const override;
    void on_shown() override;

private:
    enum class Kind { Main, Community, Saved };
    struct Row {
        lv_obj_t* title{nullptr};
        lv_obj_t* meta{nullptr};
    };

    FeedScreen(Host& host,
               viewmodel::BaseViewModel& view_model,
               app::AssetManager& assets,
               Kind kind,
               std::optional<lemmy::Community> community);

    void build_content(lv_obj_t* content) override;
    std::string footer() const;
    void reload();
    void load_more();
    void on_page(lemmy::Result<lemmy::PostPage> result, bool first_page);
    void append_post_item(const lemmy::Post& post);
    void update_row(size_t index);
    void apply_post(const lemmy::Post& post);
    int selected_index() const;
    void open_selected();
    void open_selected_community();
    void open_selected_image();
    void open_selected_link();
    void vote_selected(int direction);
    void save_selected();
    void hide_selected();
    void toggle_subscription();
    void open_account_menu();
    void open_account_switcher();
    std::string current_filter_signature();
    void new_post();
    void pick_feed();
    void pick_sort();
    void maybe_load_more();

    Kind kind_;
    std::optional<lemmy::Community> community_;
    lemmy::PostSort sort_;
    std::unique_ptr<view::widgets::SelectableList> list_;
    view::widgets::PickerPopup picker_;
    std::vector<lemmy::Post> posts_;   // parallel to list items
    std::vector<Row> rows_;            // parallel to posts_
    std::string next_page_;
    bool loading_{false};
    bool end_reached_{false};
    bool subscribing_{false};
    int skipped_read_{0};
    std::string filter_signature_;     // settings the current list was filtered with              // read posts hidden from the current load
    lv_obj_t* loading_item_{nullptr};
    unsigned generation_{0};  // ignores responses from before a reload
};

} // namespace screen
