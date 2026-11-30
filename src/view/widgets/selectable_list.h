/*
 * SPDX-License-Identifier: MIT
 *
 * A vertically scrolling list driven entirely by the keyboard. Items can be
 * taller than the viewport (long comments); moving down first scrolls through
 * the current item before selecting the next one.
 */

#pragma once

#include "lvgl.h"

#include <cstddef>
#include <functional>
#include <vector>

namespace view::widgets {

class SelectableList {
public:
    explicit SelectableList(lv_obj_t* parent);

    lv_obj_t* container() const { return container_; }

    // Creates an empty item (a flex column with the shared item style).
    lv_obj_t* add_item();
    void clear();
    // Deletes items from `keep` onward; the selection is clamped.
    void truncate(size_t keep);
    // Deletes one item.
    void remove(size_t index);

    size_t count() const { return items_.size(); }
    int selected() const { return selected_; }
    lv_obj_t* item(size_t index) const { return index < items_.size() ? items_[index] : nullptr; }

    void select(int index);
    // Returns false when there is nowhere to move.
    bool move(int delta);
    // Scrolls one viewport and selects the first item in view.
    void page(int direction);
    // Re-scrolls so the selection is visible after content changed size.
    void reveal_selected();

    // Called after the selection changes.
    void set_on_selection_changed(std::function<void(int)> callback) {
        on_selection_changed_ = std::move(callback);
    }

private:
    int viewport_height() const;
    int item_top(lv_obj_t* item) const;   // relative to the viewport top
    void scroll_into_view(lv_obj_t* item);

    lv_obj_t* container_{nullptr};
    std::vector<lv_obj_t*> items_;
    int selected_{-1};
    std::function<void(int)> on_selection_changed_;
};

} // namespace view::widgets
