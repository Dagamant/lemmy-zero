/*
 * SPDX-License-Identifier: MIT
 */

#include "picker_popup.h"

#include "styles.h"
#include "theme.h"

#include <algorithm>

namespace view::widgets {

PickerPopup::~PickerPopup() {
    close();
}

void PickerPopup::open(const std::string& title,
                       const std::vector<std::string>& options,
                       int current,
                       OnChoose on_choose) {
    close();
    on_choose_ = std::move(on_choose);
    auto& styles = Styles::get();

    backdrop_ = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(backdrop_);
    lv_obj_set_size(backdrop_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(backdrop_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(backdrop_, LV_OPA_40, 0);
    lv_obj_clear_flag(backdrop_, LV_OBJ_FLAG_SCROLLABLE);

    auto* panel = lv_obj_create(backdrop_);
    lv_obj_remove_style_all(panel);
    lv_obj_add_style(panel, styles.popup(), 0);
    // Item = text line + 1 px top/bottom padding + 1 px list gap.
    const int row_height = lv_font_get_line_height(styles.fonts().body) + 3;
    const int heading_height = lv_font_get_line_height(styles.fonts().meta_bold) + 2;
    const int rows = std::min<int>(static_cast<int>(options.size()), 6);
    lv_obj_set_size(panel, 236, 8 + heading_height + rows * row_height + 2);
    lv_obj_center(panel);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

    auto* heading = lv_label_create(panel);
    lv_label_set_text(heading, title.c_str());
    lv_obj_set_width(heading, LV_PCT(100));
    lv_label_set_long_mode(heading, LV_LABEL_LONG_DOT);
    lv_obj_set_height(heading, lv_font_get_line_height(styles.fonts().meta_bold) + 2);
    lv_obj_add_style(heading, styles.accent(), 0);
    lv_obj_set_style_text_font(heading, styles.fonts().meta_bold, 0);
    lv_obj_set_style_pad_left(heading, 4, 0);
    lv_obj_set_style_pad_bottom(heading, 2, 0);

    auto* list_holder = lv_obj_create(panel);
    lv_obj_remove_style_all(list_holder);
    lv_obj_set_width(list_holder, LV_PCT(100));
    lv_obj_set_flex_grow(list_holder, 1);
    lv_obj_clear_flag(list_holder, LV_OBJ_FLAG_SCROLLABLE);

    list_ = std::make_unique<SelectableList>(list_holder);
    for (const auto& option : options) {
        auto* item = list_->add_item();
        auto* label = lv_label_create(item);
        lv_label_set_text(label, option.c_str());
        lv_obj_set_width(label, LV_PCT(100));
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_add_style(label, styles.text(), 0);
        lv_obj_set_style_text_font(label, styles.fonts().body, 0);
        lv_obj_set_height(label, lv_font_get_line_height(styles.fonts().body));
        lv_obj_set_style_pad_ver(item, 1, 0);
    }
    lv_obj_update_layout(backdrop_);
    list_->select(std::max(current, 0));
}

void PickerPopup::close() {
    list_.reset();
    if (backdrop_ && lv_obj_is_valid(backdrop_)) {
        lv_obj_delete(backdrop_);
    }
    backdrop_ = nullptr;
}

bool PickerPopup::handle_key(uint32_t key) {
    if (!is_open()) return false;
    switch (key) {
        case LV_KEY_DOWN:
        case 'j':
        case LV_KEY_NEXT:
            list_->move(1);
            return true;
        case LV_KEY_UP:
        case 'k':
        case LV_KEY_PREV:
            list_->move(-1);
            return true;
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
        case ' ': {
            const int choice = list_->selected();
            auto callback = on_choose_;
            close();
            if (callback && choice >= 0) callback(choice);
            return true;
        }
        case LV_KEY_ESC:
        case LV_KEY_LEFT:
        case LV_KEY_BACKSPACE:
            close();
            return true;
        default:
            return true;
    }
}

} // namespace view::widgets
