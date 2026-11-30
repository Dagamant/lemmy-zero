/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "base_screen.h"

#include "asset_manager.h"
#include "bindings.h"
#include "styles.h"
#include "theme.h"

namespace screen {

BaseScreen::BaseScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : host_(host), view_model_(view_model), assets_(assets) {}

BaseScreen::~BaseScreen() {
    alive_.reset();
    title_bar_.reset();

    if (root_ && lv_obj_is_valid(root_)) {
        lv_obj_delete(root_);
    }
}

void BaseScreen::init() {
    if (root_) {
        return;
    }

    root_ = lv_obj_create(nullptr);
    lv_obj_remove_style_all(root_);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_set_size(root_, view::kScreenWidth, view::kScreenHeight);
    reactive::bind_theme(root_, view_model_.dark_mode_subject(), reactive::ThemeRole::Screen);

    title_bar_ = std::make_unique<view::widgets::TitleBar>(root_, view_model_, assets_);
    title_bar_->build();

    content_ = lv_obj_create(root_);
    lv_obj_remove_style_all(content_);
    lv_obj_set_size(content_, LV_PCT(100),
                    view::kScreenHeight - view::kTitleBarHeight - view::kFooterHeight);
    lv_obj_align(content_, LV_ALIGN_TOP_MID, 0, view::kTitleBarHeight);
    lv_obj_clear_flag(content_, LV_OBJ_FLAG_SCROLLABLE);
    reactive::bind_theme(content_, view_model_.dark_mode_subject(), reactive::ThemeRole::Surface);

    footer_ = lv_label_create(root_);
    lv_obj_add_style(footer_, view::Styles::get().footer(), 0);
    lv_obj_set_size(footer_, LV_PCT(100), view::kFooterHeight);
    lv_obj_align(footer_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_pad_left(footer_, 6, 0);
    lv_obj_set_style_pad_top(footer_, 1, 0);
    lv_label_set_long_mode(footer_, LV_LABEL_LONG_CLIP);
    lv_label_set_text(footer_, "");

    build_content(content_);
}

lv_obj_t* BaseScreen::root() const {
    return root_;
}

viewmodel::BaseViewModel& BaseScreen::view_model() {
    return view_model_;
}

app::AssetManager& BaseScreen::assets() {
    return assets_;
}

void BaseScreen::set_footer(const std::string& hints) {
    if (footer_) lv_label_set_text(footer_, hints.c_str());
}

void BaseScreen::refresh_title() {
    view_model_.set_title(title().c_str());
}

void BaseScreen::set_status(const std::string& message, bool error) {
    auto& styles = view::Styles::get();
    if (message.empty()) {
        if (status_) lv_obj_add_flag(status_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (!status_) {
        status_ = lv_label_create(content_);
        lv_obj_set_width(status_, LV_PCT(90));
        lv_label_set_long_mode(status_, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(status_, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(status_, styles.fonts().body, 0);
        lv_obj_add_flag(status_, LV_OBJ_FLAG_FLOATING);
        lv_obj_center(status_);
    }
    lv_obj_remove_style(status_, styles.muted(), 0);
    lv_obj_remove_style(status_, styles.warning(), 0);
    lv_obj_add_style(status_, error ? styles.warning() : styles.muted(), 0);
    lv_label_set_text(status_, message.c_str());
    lv_obj_remove_flag(status_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(status_);
}

} // namespace screen
