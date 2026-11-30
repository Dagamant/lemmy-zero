/*
 * SPDX-License-Identifier: MIT
 *
 * Small label helpers shared by the list screens.
 */

#pragma once

#include "lvgl.h"

#include <string>

namespace screen::labels {

// A full-width label. `wrap` false gives a single line ending in "...".
inline lv_obj_t* add(lv_obj_t* parent, const std::string& text, const lv_font_t* font, lv_style_t* style,
                     bool wrap = true) {
    auto* label = lv_label_create(parent);
    lv_label_set_text(label, text.c_str());
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, wrap ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_add_style(label, style, 0);
    if (!wrap) lv_obj_set_height(label, lv_font_get_line_height(font));
    return label;
}

// Replaces a label's style (e.g. read vs unread).
inline void restyle(lv_obj_t* label, lv_style_t* from, lv_style_t* to) {
    lv_obj_remove_style(label, from, 0);
    lv_obj_add_style(label, to, 0);
}

// Cuts text to about `max_chars` bytes on a UTF-8 boundary, adding "…".
inline std::string clip(const std::string& text, size_t max_chars) {
    if (text.size() <= max_chars) return text;
    size_t end = max_chars;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
    return text.substr(0, end) + "…";
}

} // namespace screen::labels
