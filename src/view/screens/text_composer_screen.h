/*
 * SPDX-License-Identifier: MIT
 *
 * Writes a comment or reply (or edits one): an optional context line, a
 * multi-line text box and a Send button. The caller supplies `submit`,
 * which does the API call; the screen closes itself when it succeeds.
 */

#pragma once

#include "base_screen.h"
#include "picker_popup.h"
#include "text_field.h"

#include <functional>
#include <memory>
#include <string>

namespace screen {

class TextComposerScreen : public BaseScreen {
public:
    // Call `done(nullptr)` on success or `done(&error)` on failure.
    using Done = std::function<void(const lemmy::Error*)>;
    using Submit = std::function<void(const std::string& text, Done done)>;

    struct Options {
        std::string title;         // e.g. "Reply to ada"
        std::string context;       // quoted text being replied to (may be empty)
        std::string initial_text;  // for edits
        std::string placeholder = "Write your comment";
        std::string action = "Send";
        Submit submit;
    };

    TextComposerScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets, Options options);

    bool handle_key(uint32_t key) override;
    std::string title() const override { return options_.title; }
    bool accepts_text() const override { return true; }
    std::string help_badge() const override { return "WRITE"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void focus_button(bool focused);
    void send();

    Options options_;
    std::unique_ptr<view::widgets::TextField> field_;
    lv_obj_t* button_{nullptr};
    lv_obj_t* button_label_{nullptr};
    view::widgets::PickerPopup picker_;
    bool on_button_{false};
    bool busy_{false};
};

} // namespace screen
