/*
 * SPDX-License-Identifier: MIT
 */

#include "image_screen.h"

#include "image.h"
#include "image_box.h"
#include "text.h"
#include "theme.h"

namespace screen {
namespace {

// Tall images in full-width mode are limited to this many screens.
constexpr int kMaxScreens = 8;
// Largest side in full-size mode (ARGB8888: 2048x2048 is 16 MB).
constexpr int kFullSizeMax = 2048;
constexpr int kPanStep = 40;

const char* mode_name(int mode) {
    switch (mode) {
        case 0: return "Full width";
        case 1: return "Full size";
        default: return "Fit";
    }
}

} // namespace

std::vector<std::string> post_image_urls(const lemmy::Post& post, int size) {
    std::vector<std::string> urls;
    if (lemmy::image::looks_like_image_url(post.url)) urls.push_back(lemmy::image::sized_url(post.url, size));
    if (!post.thumbnail_url.empty()) urls.push_back(lemmy::image::sized_url(post.thumbnail_url, size));
    return urls;
}

std::unique_ptr<ImageScreen> ImageScreen::for_post(Host& host,
                                                   viewmodel::BaseViewModel& view_model,
                                                   app::AssetManager& assets,
                                                   const lemmy::Post& post) {
    auto urls = post_image_urls(post, kFullSizeMax);
    if (urls.empty()) return nullptr;
    return std::make_unique<ImageScreen>(host, view_model, assets,
                                         lemmy::text::single_line(lemmy::text::markdown_to_plain(post.name)),
                                         std::move(urls));
}

ImageScreen::ImageScreen(Host& host,
                         viewmodel::BaseViewModel& view_model,
                         app::AssetManager& assets,
                         std::string caption,
                         std::vector<std::string> urls)
    : BaseScreen(host, view_model, assets), caption_(std::move(caption)), urls_(std::move(urls)) {
    init();
}

std::string ImageScreen::title() const {
    return std::string(mode_name(static_cast<int>(mode_))) + " · " + caption_;
}

std::vector<view::widgets::HelpRow> ImageScreen::help_rows() const {
    return {
        {"Enter", "Full width / full size / fit"},
        {"f x z c", "Pan up / down / left / right"},
        {"j k", "Pan down / up"},
        {"Space  b", "Page down / up"},
        {"Home", "Back to the top left"},
        {"Esc", "Back"},
    };
}

void ImageScreen::build_content(lv_obj_t* content) {
    set_footer("Enter zoom  f/x/z/c pan  Esc back  ? keys");
    scroller_ = lv_obj_create(content);
    lv_obj_remove_style_all(scroller_);
    lv_obj_set_size(scroller_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scroller_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scroller_, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(scroller_, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_clear_flag(scroller_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(scroller_, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_clear_flag(scroller_, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    show();
}

void ImageScreen::show() {
    lv_obj_clean(scroller_);
    lv_obj_scroll_to(scroller_, 0, 0, LV_ANIM_OFF);
    lv_obj_update_layout(scroller_);
    const int width = lv_obj_get_content_width(scroller_);
    const int height = lv_obj_get_content_height(scroller_);

    view::widgets::ImageBoxOptions options;
    options.shrink_to_image = true;
    switch (mode_) {
        case Mode::FullWidth:
            options.fit = lemmy::image::Fit::Width;
            options.decode_width = width;
            options.decode_height = height * kMaxScreens;
            break;
        case Mode::FullSize:
            options.fit = lemmy::image::Fit::Contain;
            options.decode_width = kFullSizeMax;
            options.decode_height = kFullSizeMax;
            break;
        case Mode::Fit:
            options.fit = lemmy::image::Fit::Contain;
            break;
    }
    options.on_loaded = [this](lv_obj_t* box) { place(box); };

    // Start as a screen-sized box so the loading text is centered.
    auto* box = view::widgets::image_box_create(scroller_, width, height);
    lv_obj_set_style_border_width(box, 0, 0);
    lv_obj_set_style_radius(box, 0, 0);
    lv_obj_set_style_bg_color(box, lv_color_black(), 0);
    view::widgets::image_box_set_message(box, "Loading image…");
    view::widgets::image_box_load(box, host().images(), urls_, options);
    refresh_title();
}

void ImageScreen::place(lv_obj_t* box) {
    // Centered when smaller than the screen; otherwise from the top left, so
    // every part can be scrolled to.
    lv_obj_update_layout(scroller_);
    const int view_w = lv_obj_get_content_width(scroller_);
    const int view_h = lv_obj_get_content_height(scroller_);
    const int w = lv_obj_get_width(box);
    const int h = lv_obj_get_height(box);
    lv_obj_set_pos(box, w < view_w ? (view_w - w) / 2 : 0, h < view_h ? (view_h - h) / 2 : 0);
    lv_obj_scroll_to(scroller_, 0, 0, LV_ANIM_OFF);
}

void ImageScreen::scroll_by(int dx, int dy) {
    lv_obj_scroll_by_bounded(scroller_, -dx, -dy, LV_ANIM_OFF);
}

bool ImageScreen::handle_key(uint32_t key) {
    const int page = lv_obj_get_content_height(scroller_) - 20;
    switch (key) {
        case LV_KEY_ENTER:
            mode_ = static_cast<Mode>((static_cast<int>(mode_) + 1) % 3);
            show();
            return true;
        case 'j':
        case LV_KEY_DOWN:
            scroll_by(0, kPanStep);
            return true;
        case 'k':
        case LV_KEY_UP:
            scroll_by(0, -kPanStep);
            return true;
        case LV_KEY_LEFT:
            scroll_by(-kPanStep, 0);
            return true;
        case LV_KEY_RIGHT:
            scroll_by(kPanStep, 0);
            return true;
        case ' ':
        case LV_KEY_NEXT:
            scroll_by(0, page);
            return true;
        case 'b':
        case LV_KEY_PREV:
            scroll_by(0, -page);
            return true;
        case LV_KEY_HOME:
            lv_obj_scroll_to(scroller_, 0, 0, LV_ANIM_OFF);
            return true;
        case 't':
            view_model().toggle_dark_mode();
            return true;
        default:
            return false;
    }
}

} // namespace screen
