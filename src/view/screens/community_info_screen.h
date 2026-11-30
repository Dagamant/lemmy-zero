/*
 * SPDX-License-Identifier: MIT
 *
 * A community's sidebar: title, counts, description and moderators.
 * m joins or leaves; Enter on a moderator opens their profile.
 */

#pragma once

#include "base_screen.h"
#include "selectable_list.h"

#include <memory>
#include <string>
#include <vector>

namespace screen {

class CommunityInfoScreen : public BaseScreen {
public:
    CommunityInfoScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets,
                        lemmy::Community community);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override { return "COMMUNITY"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void reload();
    void show();
    void toggle_subscription();
    std::string counts_text() const;

    lemmy::Community community_;
    lemmy::CommunityDetails details_;
    bool loaded_{false};
    bool subscribing_{false};
    std::unique_ptr<view::widgets::SelectableList> list_;
    lv_obj_t* counts_label_{nullptr};
    size_t first_moderator_item_{0};
};

} // namespace screen
