/*
 * SPDX-License-Identifier: MIT
 *
 * A person's profile: name, bio, counts and the communities they moderate,
 * then their newest posts and comments.
 */

#pragma once

#include "base_screen.h"
#include "picker_popup.h"
#include "selectable_list.h"

#include <memory>
#include <string>
#include <vector>

namespace screen {

class ProfileScreen : public BaseScreen {
public:
    ProfileScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets,
                  lemmy::Person person);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override { return "PROFILE"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    enum class Filter { Overview, Posts, Comments };

    struct Row {
        enum class Kind { Post, Comment, LoadMore } kind;
        size_t index{};  // into posts_ or comments_
    };

    void build_content(lv_obj_t* content) override;
    void reload();
    void load_page(int page);
    void show();
    void build_header();
    void open_selected();
    void pick_filter();
    bool is_me();

    lemmy::Person person_;
    lemmy::PersonDetails details_;
    bool loaded_{false};
    std::unique_ptr<view::widgets::SelectableList> list_;
    view::widgets::PickerPopup picker_;
    std::vector<lemmy::Post> posts_;
    std::vector<lemmy::Comment> comments_;
    std::vector<Row> rows_;   // parallel to list items 1..n (item 0 is the header)
    int next_page_{1};
    bool has_more_{false};
    bool loading_{false};
    unsigned generation_{0};
    Filter filter_{Filter::Overview};
};

} // namespace screen
