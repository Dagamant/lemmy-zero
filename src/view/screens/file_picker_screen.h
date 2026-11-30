/*
 * SPDX-License-Identifier: MIT
 *
 * Pick an image file on the device: folders and images on the left, a
 * preview of the selected image on the right.
 */

#pragma once

#include "base_screen.h"
#include "selectable_list.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace screen {

class FilePickerScreen : public BaseScreen {
public:
    using OnPick = std::function<void(const std::string& path)>;

    // Starts in the last folder used, else ~/Pictures, else the home folder.
    FilePickerScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets, OnPick on_pick);
    ~FilePickerScreen() override;

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    std::string help_badge() const override { return "PICK IMAGE"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

    // True for file names the picker offers (jpg, jpeg, png, webp, gif).
    static bool is_image_name(const std::string& name);

private:
    struct Entry {
        std::string name;
        bool directory{};
        uintmax_t size{};
    };

    void build_content(lv_obj_t* content) override;
    void open_dir(const std::string& dir, const std::string& select_name = "");
    void show_preview();
    void activate();
    void go_up();

    OnPick on_pick_;
    std::string dir_;
    std::vector<Entry> entries_;
    std::unique_ptr<view::widgets::SelectableList> list_;
    lv_obj_t* preview_area_{nullptr};
    lv_obj_t* preview_{nullptr};
    lv_obj_t* caption_{nullptr};
    lv_timer_t* preview_timer_{nullptr};
};

} // namespace screen
