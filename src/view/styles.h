/*
 * SPDX-License-Identifier: MIT
 *
 * Shared fonts and LVGL styles for the Lemmy screens. Styles are updated in
 * place when the theme changes, so every object using them restyles itself.
 */

#pragma once

#include "theme.h"

#include "lvgl.h"

namespace app {
class AssetManager;
}

namespace view {

struct Fonts {
    const lv_font_t* title{nullptr};     // post titles, 13 px medium
    const lv_font_t* body{nullptr};      // body text, 12 px
    const lv_font_t* item{nullptr};      // list item titles, 12 px medium
    const lv_font_t* meta{nullptr};      // metadata lines, 10 px
    const lv_font_t* meta_bold{nullptr}; // usernames, 10 px medium
    const lv_font_t* footer{nullptr};    // key hints, 10 px
};

class Styles {
public:
    static Styles& get();

    void init(app::AssetManager& assets, bool dark_mode);
    void apply_palette(bool dark_mode);

    const Fonts& fonts() const { return fonts_; }
    const ThemePalette& colors() const { return colors_; }

    lv_style_t* text() { return &text_; }
    lv_style_t* muted() { return &muted_; }
    lv_style_t* accent() { return &accent_; }
    lv_style_t* positive() { return &positive_; }
    lv_style_t* negative() { return &negative_; }
    lv_style_t* warning() { return &warning_; }
    lv_style_t* item() { return &item_; }
    lv_style_t* selected() { return &selected_; }
    lv_style_t* footer() { return &footer_; }
    lv_style_t* popup() { return &popup_; }
    // Frame and placeholder for images while they load.
    lv_style_t* image_box() { return &image_box_; }

private:
    Styles() = default;

    bool initialized_{false};
    Fonts fonts_;
    ThemePalette colors_{};
    lv_style_t text_;
    lv_style_t muted_;
    lv_style_t accent_;
    lv_style_t positive_;
    lv_style_t negative_;
    lv_style_t warning_;
    lv_style_t item_;
    lv_style_t selected_;
    lv_style_t footer_;
    lv_style_t popup_, image_box_;
};

} // namespace view
