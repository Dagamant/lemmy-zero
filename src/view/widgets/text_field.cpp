/*
 * SPDX-License-Identifier: MIT
 */

#include "text_field.h"

#include "styles.h"

namespace view::widgets {

TextField::TextField(lv_obj_t* parent, const std::string& placeholder, int height, uint32_t max_length)
    : multiline_(height > 0) {
    auto& styles = Styles::get();
    textarea_ = lv_textarea_create(parent);
    // Keys come from the screen; keep LVGL's keypad group from typing too.
    if (lv_obj_get_group(textarea_)) lv_group_remove_obj(textarea_);
    lv_textarea_set_one_line(textarea_, !multiline_);
    lv_textarea_set_placeholder_text(textarea_, placeholder.c_str());
    if (max_length) lv_textarea_set_max_length(textarea_, max_length);
    lv_obj_set_width(textarea_, LV_PCT(100));
    lv_obj_set_style_text_font(textarea_, styles.fonts().body, 0);
    lv_obj_set_style_pad_all(textarea_, 3, 0);
    lv_obj_set_style_pad_hor(textarea_, 5, 0);
    lv_obj_set_style_radius(textarea_, 3, 0);
    lv_obj_set_style_bg_opa(textarea_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(textarea_, 1, 0);
    lv_obj_set_style_border_color(textarea_, styles.colors().border, 0);
    lv_obj_set_style_text_color(textarea_, styles.colors().text, 0);
    lv_obj_set_style_text_color(textarea_, styles.colors().text_disabled, LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(textarea_, styles.colors().primary, LV_PART_CURSOR);
    lv_obj_set_style_border_width(textarea_, 2, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_scrollbar_mode(textarea_, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_clear_flag(textarea_, LV_OBJ_FLAG_CLICKABLE);
    if (multiline_) {
        lv_obj_set_height(textarea_, height);
    } else {
        lv_obj_set_height(textarea_, lv_font_get_line_height(styles.fonts().body) + 8);
    }
}

std::string TextField::text() const {
    const char* text = lv_textarea_get_text(textarea_);
    return text ? text : "";
}

void TextField::set_text(const std::string& text) {
    lv_textarea_set_text(textarea_, text.c_str());
}

void TextField::set_focused(bool focused) {
    auto& styles = Styles::get();
    if (focused) {
        lv_obj_add_state(textarea_, LV_STATE_FOCUSED);
        lv_obj_send_event(textarea_, LV_EVENT_FOCUSED, nullptr);  // shows the blinking cursor
        lv_obj_set_style_border_color(textarea_, styles.colors().primary, 0);
        lv_obj_set_style_border_width(textarea_, 2, 0);
    } else {
        lv_obj_remove_state(textarea_, LV_STATE_FOCUSED);
        lv_obj_send_event(textarea_, LV_EVENT_DEFOCUSED, nullptr);
        lv_obj_set_style_border_color(textarea_, styles.colors().border, 0);
        lv_obj_set_style_border_width(textarea_, 1, 0);
    }
}

bool TextField::handle_key(uint32_t key) {
    switch (key) {
        case LV_KEY_BACKSPACE:
            lv_textarea_delete_char(textarea_);
            return true;
        case LV_KEY_DEL:
            lv_textarea_delete_char_forward(textarea_);
            return true;
        case LV_KEY_LEFT:
            lv_textarea_cursor_left(textarea_);
            return true;
        case LV_KEY_RIGHT:
            lv_textarea_cursor_right(textarea_);
            return true;
        case LV_KEY_HOME:
            lv_textarea_set_cursor_pos(textarea_, 0);
            return true;
        case LV_KEY_END:
            lv_textarea_set_cursor_pos(textarea_, LV_TEXTAREA_CURSOR_LAST);
            return true;
        case LV_KEY_UP:
            if (!multiline_) return false;
            lv_textarea_cursor_up(textarea_);
            return true;
        case LV_KEY_DOWN:
            if (!multiline_) return false;
            lv_textarea_cursor_down(textarea_);
            return true;
        case LV_KEY_ENTER:
            if (!multiline_) return false;
            lv_textarea_add_char(textarea_, '\n');
            return true;
        default:
            break;
    }
    if (key >= 0x20 && key < 0x7f) {
        lv_textarea_add_char(textarea_, key);
        return true;
    }
    return false;
}

} // namespace view::widgets
