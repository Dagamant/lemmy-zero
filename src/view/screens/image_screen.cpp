/*
 * SPDX-License-Identifier: MIT
 */

#include "image_screen.h"

#include "image_box.h"
#include "theme.h"

namespace screen {
namespace {

// Tall images in full-width mode are limited to this many screens.
constexpr int kMaxScreens = 8;

} // namespace

ImageScreen::ImageScreen(Host& host,
                         viewmodel::BaseViewModel& view_model,
                         app::AssetManager& assets,
                         std::string caption,
                         std::vector<std::string> urls)
    : BaseScreen(host, view_model, assets), caption_(std::move(caption)), urls_(std::move(urls)) {
    init();
}

std::string ImageScreen::title() const {
    return (full_width_ ? "Full width · " : "Fit · ") + caption_;
}

std::vector<view::widgets::HelpRow> ImageScreen::help_rows() const {
    return {
        {"Enter / c", "Fit screen / full width"},
        {"f x / j k", "Scroll (full width)"},
        {"Space  b", "Page down / up"},
        {"Esc / z", "Back"},
    };
}

void ImageScreen::build_content(lv_obj_t* content) {
    set_footer("Enter zoom  f/x scroll  z back  ? keys");
    scroller_ = lv_obj_create(content);
    lv_obj_remove_style_all(scroller_);
    lv_obj_set_size(scroller_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scroller_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scroller_, LV_OPA_COVER, 0);
    lv_obj_set_flex_flow(scroller_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollbar_mode(scroller_, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_clear_flag(scroller_, LV_OBJ_FLAG_CLICKABLE);
    show();
}

void ImageScreen::show() {
    lv_obj_clean(scroller_);
    // Fitted images sit in the middle; full-width ones start at the top so
    // all of a tall image can be scrolled to.
    lv_obj_set_flex_align(scroller_, full_width_ ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_scroll_to_y(scroller_, 0, LV_ANIM_OFF);
    lv_obj_update_layout(scroller_);
    const int width = lv_obj_get_content_width(scroller_);
    const int height = lv_obj_get_content_height(scroller_);

    view::widgets::ImageBoxOptions options;
    options.fit = lemmy::image::Fit::Contain;
    options.shrink_to_image = true;
    if (full_width_) {
        options.decode_width = width;
        options.decode_height = height * kMaxScreens;
    }
    // Start as a screen-sized box so the loading text is centered.
    auto* box = view::widgets::image_box_create(scroller_, width, height);
    lv_obj_set_style_border_width(box, 0, 0);
    lv_obj_set_style_radius(box, 0, 0);
    lv_obj_set_style_bg_color(box, lv_color_black(), 0);
    view::widgets::image_box_set_message(box, "Loading image…");
    view::widgets::image_box_load(box, host().images(), urls_, options);
    refresh_title();
}

void ImageScreen::scroll_by(int dy) {
    lv_obj_scroll_by_bounded(scroller_, 0, -dy, LV_ANIM_OFF);
}

bool ImageScreen::handle_key(uint32_t key) {
    const int page = lv_obj_get_content_height(scroller_) - 20;
    switch (key) {
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
            full_width_ = !full_width_;
            show();
            return true;
        case 'j':
        case LV_KEY_DOWN:
            scroll_by(40);
            return true;
        case 'k':
        case LV_KEY_UP:
            scroll_by(-40);
            return true;
        case ' ':
        case LV_KEY_NEXT:
            scroll_by(page);
            return true;
        case 'b':
        case LV_KEY_PREV:
            scroll_by(-page);
            return true;
        case LV_KEY_HOME:
            lv_obj_scroll_to_y(scroller_, 0, LV_ANIM_OFF);
            return true;
        case 't':
            view_model().toggle_dark_mode();
            return true;
        default:
            return false;
    }
}

} // namespace screen
