/*
 * SPDX-License-Identifier: MIT
 *
 * Choose a Lemmy instance: type a host name or pick a suggestion.
 */

#pragma once

#include "base_screen.h"
#include "selectable_list.h"

#include <memory>
#include <string>
#include <vector>

namespace screen {

class InstanceScreen : public BaseScreen {
public:
    InstanceScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool handle_key(uint32_t key) override;
    std::string title() const override { return "Choose an instance"; }
    bool accepts_text() const override { return true; }
    std::string help_badge() const override { return "INSTANCE"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void refresh_suggestions();
    void update_input_label();
    void connect_to(const std::string& input);

    lv_obj_t* input_label_{nullptr};
    std::unique_ptr<view::widgets::SelectableList> list_;
    std::vector<std::string> visible_;
    std::string input_;
    bool connecting_{false};
};

} // namespace screen
