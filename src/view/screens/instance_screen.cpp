/*
 * SPDX-License-Identifier: MIT
 */

#include "instance_screen.h"

#include "styles.h"

#include <algorithm>
#include <array>

namespace screen {
namespace {

// Well-known general-purpose instances. Typing filters the list; any host
// name can be entered.
constexpr std::array<const char*, 8> kSuggestions = {
    "lemmy.world",
    "lemmy.ml",
    "sh.itjust.works",
    "programming.dev",
    "lemmy.zip",
    "feddit.org",
    "lemmy.dbzer0.com",
    "beehaw.org",
};

bool is_text_key(uint32_t key) {
    return key >= 0x20 && key < 0x7f;
}

} // namespace

InstanceScreen::InstanceScreen(Host& host,
                               viewmodel::BaseViewModel& view_model,
                               app::AssetManager& assets)
    : BaseScreen(host, view_model, assets) {
    init();
}

std::vector<view::widgets::HelpRow> InstanceScreen::help_rows() const {
    return {
        {"Type", "Enter an instance host"},
        {"Up / Down", "Pick a suggestion"},
        {"Enter", "Connect"},
        {"Backspace", "Delete a character"},
        {"Hold Esc", "Exit"},
    };
}

void InstanceScreen::build_content(lv_obj_t* content) {
    auto& styles = view::Styles::get();
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(content, 4, 0);
    lv_obj_set_style_pad_row(content, 3, 0);

    auto* prompt = lv_label_create(content);
    lv_label_set_text(prompt, "Type a Lemmy instance, or pick one below:");
    lv_obj_add_style(prompt, styles.muted(), 0);
    lv_obj_set_style_text_font(prompt, styles.fonts().meta, 0);

    auto* field = lv_obj_create(content);
    lv_obj_remove_style_all(field);
    lv_obj_set_size(field, LV_PCT(100), 20);
    lv_obj_set_style_border_width(field, 1, 0);
    lv_obj_set_style_border_color(field, styles.colors().primary, 0);
    lv_obj_set_style_radius(field, 3, 0);
    lv_obj_set_style_pad_hor(field, 5, 0);
    lv_obj_clear_flag(field, LV_OBJ_FLAG_SCROLLABLE);

    input_label_ = lv_label_create(field);
    lv_obj_add_style(input_label_, styles.text(), 0);
    lv_obj_set_style_text_font(input_label_, styles.fonts().body, 0);
    lv_label_set_long_mode(input_label_, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(input_label_, LV_PCT(100));
    lv_obj_align(input_label_, LV_ALIGN_LEFT_MID, 0, 0);

    auto* list_holder = lv_obj_create(content);
    lv_obj_remove_style_all(list_holder);
    lv_obj_set_width(list_holder, LV_PCT(100));
    lv_obj_set_flex_grow(list_holder, 1);
    lv_obj_clear_flag(list_holder, LV_OBJ_FLAG_SCROLLABLE);
    list_ = std::make_unique<view::widgets::SelectableList>(list_holder);

    set_footer("type host   Up/Down pick   Enter connect   Fn+H help");
    update_input_label();
    refresh_suggestions();
}

void InstanceScreen::update_input_label() {
    // A trailing bar works as a cursor; the field shows the end of long input.
    const std::string shown = input_.empty() ? "|" : input_ + "|";
    lv_label_set_text(input_label_, shown.c_str());
    if (input_.empty()) {
        lv_obj_add_style(input_label_, view::Styles::get().muted(), 0);
    } else {
        lv_obj_remove_style(input_label_, view::Styles::get().muted(), 0);
    }
}

void InstanceScreen::refresh_suggestions() {
    auto& styles = view::Styles::get();
    visible_.clear();
    for (const char* host : kSuggestions) {
        if (input_.empty() || std::string(host).find(input_) != std::string::npos) {
            visible_.emplace_back(host);
        }
    }
    list_->clear();
    for (const auto& host : visible_) {
        auto* item = list_->add_item();
        auto* label = lv_label_create(item);
        lv_label_set_text(label, host.c_str());
        lv_obj_add_style(label, styles.text(), 0);
        lv_obj_set_style_text_font(label, styles.fonts().body, 0);
        lv_obj_set_style_pad_ver(item, 1, 0);
    }
    // With no input, preselect the first suggestion; with input, the typed
    // text wins until the user moves into the list.
    if (input_.empty() && !visible_.empty()) list_->select(0);
}

bool InstanceScreen::handle_key(uint32_t key) {
    if (connecting_) return key != LV_KEY_ESC;

    switch (key) {
        case LV_KEY_DOWN:
        case LV_KEY_NEXT:
            if (list_->selected() < 0 && list_->count() > 0) {
                list_->select(0);
            } else {
                list_->move(1);
            }
            return true;
        case LV_KEY_UP:
        case LV_KEY_PREV:
            list_->move(-1);
            return true;
        case LV_KEY_BACKSPACE:
        case LV_KEY_DEL:
            if (!input_.empty()) {
                input_.pop_back();
                update_input_label();
                refresh_suggestions();
            }
            return true;
        case LV_KEY_ENTER: {
            const int selected = list_->selected();
            if (selected >= 0 && selected < static_cast<int>(visible_.size())) {
                connect_to(visible_[selected]);
            } else {
                connect_to(input_);
            }
            return true;
        }
        default:
            break;
    }

    if (is_text_key(key) && input_.size() < 80) {
        input_ += static_cast<char>(std::tolower(static_cast<int>(key)));
        update_input_label();
        refresh_suggestions();
        return true;
    }
    return false;
}

void InstanceScreen::connect_to(const std::string& input) {
    const auto url = lemmy::normalize_instance_url(input);
    if (url.empty()) {
        host().toast("Enter an instance like lemmy.world", ToastKind::Warning);
        return;
    }

    connecting_ = true;
    set_status("Connecting to " + lemmy::instance_host(url) + "...");
    lv_obj_add_flag(list_->container(), LV_OBJ_FLAG_HIDDEN);
    set_footer("connecting...");

    host().connect(url, guarded([this, url](const lemmy::Error& error) {
        connecting_ = false;
        set_status("");
        lv_obj_remove_flag(list_->container(), LV_OBJ_FLAG_HIDDEN);
        set_footer("type host   Up/Down pick   Enter connect   Fn+H help");
        host().toast("Couldn't reach " + lemmy::instance_host(url) + ": " + error.message,
                     ToastKind::Error);
    }));
}

} // namespace screen
