/*
 * SPDX-License-Identifier: MIT
 */

#include "selectable_list.h"

#include "styles.h"

#include <algorithm>

namespace view::widgets {
namespace {

constexpr int kMargin = 2;

} // namespace

SelectableList::SelectableList(lv_obj_t* parent) {
    container_ = lv_obj_create(parent);
    lv_obj_remove_style_all(container_);
    lv_obj_set_size(container_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(container_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(container_, 1, 0);
    lv_obj_set_scrollbar_mode(container_, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_scroll_dir(container_, LV_DIR_VER);
    lv_obj_add_flag(container_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(container_, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_clear_flag(container_, LV_OBJ_FLAG_SCROLL_MOMENTUM);
}

lv_obj_t* SelectableList::add_item() {
    auto* item = lv_obj_create(container_);
    lv_obj_remove_style_all(item);
    lv_obj_add_style(item, Styles::get().item(), 0);
    lv_obj_add_style(item, Styles::get().selected(), LV_STATE_CHECKED);
    lv_obj_set_size(item, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(item, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(item, 1, 0);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_CLICKABLE);
    items_.push_back(item);
    return item;
}

void SelectableList::clear() {
    lv_obj_clean(container_);
    items_.clear();
    selected_ = -1;
    lv_obj_scroll_to_y(container_, 0, LV_ANIM_OFF);
}

void SelectableList::truncate(size_t keep) {
    while (items_.size() > keep) {
        lv_obj_delete(items_.back());
        items_.pop_back();
    }
    if (selected_ >= static_cast<int>(items_.size())) {
        selected_ = static_cast<int>(items_.size()) - 1;
        if (selected_ >= 0) lv_obj_add_state(items_[selected_], LV_STATE_CHECKED);
    }
}

void SelectableList::remove(size_t index) {
    if (index >= items_.size()) return;
    lv_obj_delete(items_[index]);
    items_.erase(items_.begin() + static_cast<long>(index));
    if (selected_ == static_cast<int>(index)) {
        selected_ = -1;
        if (!items_.empty()) {
            selected_ = std::min<int>(static_cast<int>(index), static_cast<int>(items_.size()) - 1);
            lv_obj_add_state(items_[selected_], LV_STATE_CHECKED);
        }
    } else if (selected_ > static_cast<int>(index)) {
        --selected_;
    }
}

void SelectableList::select(int index) {
    if (items_.empty()) {
        selected_ = -1;
        return;
    }
    index = std::clamp(index, 0, static_cast<int>(items_.size()) - 1);
    if (selected_ >= 0 && selected_ < static_cast<int>(items_.size())) {
        lv_obj_remove_state(items_[selected_], LV_STATE_CHECKED);
    }
    selected_ = index;
    lv_obj_add_state(items_[selected_], LV_STATE_CHECKED);
    scroll_into_view(items_[selected_]);
    if (on_selection_changed_) on_selection_changed_(selected_);
}

int SelectableList::viewport_height() const {
    return lv_obj_get_content_height(container_);
}

int SelectableList::item_top(lv_obj_t* item) const {
    lv_area_t item_area;
    lv_area_t container_area;
    lv_obj_get_coords(item, &item_area);
    lv_obj_get_content_coords(container_, &container_area);
    return item_area.y1 - container_area.y1;
}

void SelectableList::scroll_into_view(lv_obj_t* item) {
    lv_obj_update_layout(container_);
    const int top = item_top(item);
    const int height = lv_obj_get_height(item);
    const int view = viewport_height();
    if (top < 0) {
        lv_obj_scroll_by(container_, 0, -top, LV_ANIM_OFF);
    } else if (top + height > view) {
        // Tall items are aligned to the top; short ones to the bottom.
        const int delta = height > view ? top : top + height - view;
        lv_obj_scroll_by(container_, 0, -delta, LV_ANIM_OFF);
    }
}

void SelectableList::reveal_selected() {
    if (selected_ >= 0 && selected_ < static_cast<int>(items_.size())) {
        scroll_into_view(items_[selected_]);
    }
}

bool SelectableList::move(int delta) {
    if (items_.empty()) return false;
    if (selected_ < 0) {
        select(0);
        return true;
    }
    lv_obj_update_layout(container_);
    auto* current = items_[selected_];
    const int view = viewport_height();
    const int top = item_top(current);
    const int bottom = top + lv_obj_get_height(current);
    const int step = std::max(view * 3 / 4, 20);

    if (delta > 0 && bottom > view + kMargin) {
        lv_obj_scroll_by(container_, 0, -std::min(step, bottom - view), LV_ANIM_OFF);
        return true;
    }
    if (delta < 0 && top < -kMargin) {
        lv_obj_scroll_by(container_, 0, std::min(step, -top), LV_ANIM_OFF);
        return true;
    }

    const int next = selected_ + (delta > 0 ? 1 : -1);
    if (next < 0 || next >= static_cast<int>(items_.size())) return false;

    // Moving up onto a tall item shows its end first, so reading upward works.
    lv_obj_remove_state(current, LV_STATE_CHECKED);
    selected_ = next;
    auto* target = items_[selected_];
    lv_obj_add_state(target, LV_STATE_CHECKED);
    if (delta < 0 && lv_obj_get_height(target) > view) {
        const int target_bottom = item_top(target) + lv_obj_get_height(target);
        lv_obj_scroll_by(container_, 0, -(target_bottom - view), LV_ANIM_OFF);
    } else {
        scroll_into_view(target);
    }
    if (on_selection_changed_) on_selection_changed_(selected_);
    return true;
}

void SelectableList::page(int direction) {
    if (items_.empty()) return;
    const int view = viewport_height();
    lv_obj_scroll_by(container_, 0, direction > 0 ? -view : view, LV_ANIM_OFF);
    lv_obj_update_layout(container_);

    // Select the first item whose top is visible (or the last one partly visible).
    int candidate = -1;
    for (size_t i = 0; i < items_.size(); ++i) {
        const int top = item_top(items_[i]);
        const int bottom = top + lv_obj_get_height(items_[i]);
        if (bottom > 0 && top < view) {
            candidate = static_cast<int>(i);
            if (top >= 0) break;
        }
    }
    if (candidate < 0) candidate = direction > 0 ? static_cast<int>(items_.size()) - 1 : 0;
    if (candidate == selected_) return;
    if (selected_ >= 0) lv_obj_remove_state(items_[selected_], LV_STATE_CHECKED);
    selected_ = candidate;
    lv_obj_add_state(items_[selected_], LV_STATE_CHECKED);
    if (on_selection_changed_) on_selection_changed_(selected_);
}

} // namespace view::widgets
