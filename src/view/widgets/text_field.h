/*
 * SPDX-License-Identifier: MIT
 *
 * A keyboard-driven text box (LVGL textarea) for composers. The screen owns
 * focus: it calls set_focused() and forwards keys to handle_key().
 */

#pragma once

#include "lvgl.h"

#include <string>

namespace view::widgets {

class TextField {
public:
    // height 0 = one line.
    TextField(lv_obj_t* parent, const std::string& placeholder, int height = 0, uint32_t max_length = 0);

    lv_obj_t* obj() const { return textarea_; }
    bool multiline() const { return multiline_; }

    std::string text() const;
    void set_text(const std::string& text);

    void set_focused(bool focused);

    // Typing, Backspace/Del and cursor keys. Enter adds a new line in a
    // multi-line field. Up/Down are used only by multi-line fields (one-line
    // fields leave them for moving between fields). Returns true if used.
    bool handle_key(uint32_t key);

private:
    lv_obj_t* textarea_{nullptr};
    bool multiline_{false};
};

} // namespace view::widgets
