/*
 * SPDX-License-Identifier: MIT
 *
 * Modal single-choice list (sort and feed pickers). While open, the owning
 * screen forwards keys to handle_key().
 */

#pragma once

#include "selectable_list.h"

#include "lvgl.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace view::widgets {

class PickerPopup {
public:
    using OnChoose = std::function<void(int index)>;

    PickerPopup() = default;
    ~PickerPopup();

    PickerPopup(const PickerPopup&) = delete;
    PickerPopup& operator=(const PickerPopup&) = delete;

    void open(const std::string& title,
              const std::vector<std::string>& options,
              int current,
              OnChoose on_choose);
    void close();
    bool is_open() const { return backdrop_ != nullptr; }

    // Up/Down/j/k move, Enter/Right choose, Esc/Left close. Always consumes keys.
    bool handle_key(uint32_t key);

private:
    lv_obj_t* backdrop_{nullptr};
    std::unique_ptr<SelectableList> list_;
    OnChoose on_choose_;
};

} // namespace view::widgets
