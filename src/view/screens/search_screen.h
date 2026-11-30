/*
 * SPDX-License-Identifier: MIT
 *
 * Search posts, comments, communities or users (one type at a time),
 * optionally inside one community. Type the query and press Enter; Tab
 * changes the type; Down moves into the results.
 */

#pragma once

#include "base_screen.h"
#include "selectable_list.h"
#include "text_field.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace screen {

class SearchScreen : public BaseScreen {
public:
    SearchScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets,
                 std::optional<lemmy::Community> scope = std::nullopt);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override { return "SEARCH"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;
    bool accepts_text() const override { return in_field_; }

private:
    void build_content(lv_obj_t* content) override;
    void run(int page);
    void show(bool keep_selection);
    void next_type();
    void focus_field(bool in_field);
    void open_selected();
    void update_footer();
    size_t result_count() const;

    std::optional<lemmy::Community> scope_;
    lemmy::SearchType type_{lemmy::SearchType::Posts};
    std::unique_ptr<view::widgets::TextField> field_;
    std::unique_ptr<view::widgets::SelectableList> list_;
    lv_obj_t* status_label_{nullptr};
    lemmy::SearchResults results_;
    std::string query_;           // the query the results are for
    int next_page_{1};
    bool has_more_{false};
    bool loading_{false};
    bool in_field_{true};
    unsigned generation_{0};
};

} // namespace screen
