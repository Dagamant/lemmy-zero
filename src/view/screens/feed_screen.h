/*
 * SPDX-License-Identifier: MIT
 *
 * A list of posts: the instance's Local/All feed, or one community.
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

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override { return community_ ? "COMMUNITY" : "FEED"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void reload();
    void load_more();
    void on_page(lemmy::Result<lemmy::PostPage> result, bool first_page);
    void append_post_item(const lemmy::Post& post);
    void open_selected();
    void open_selected_community();
    void open_selected_image();
    void pick_feed();
    void pick_sort();
    void maybe_load_more();

    std::optional<lemmy::Community> community_;
    lemmy::PostSort sort_;
    std::unique_ptr<view::widgets::SelectableList> list_;
    view::widgets::PickerPopup picker_;
    std::vector<lemmy::Post> posts_;
    std::string next_page_;
    bool loading_{false};
    bool end_reached_{false};
    lv_obj_t* loading_item_{nullptr};
    unsigned generation_{0};  // ignores responses from before a reload
};

} // namespace screen
