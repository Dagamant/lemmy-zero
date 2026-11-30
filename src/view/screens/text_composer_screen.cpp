/*
 * SPDX-License-Identifier: MIT
 */

#include "text_composer_screen.h"

#include "styles.h"

namespace screen {
namespace {

constexpr uint32_t kMaxLength = 10000;  // Lemmy's comment limit

std::string trim(const std::string& text) {
    const auto begin = text.find_first_not_of(" \n\t");
    if (begin == std::string::npos) return {};
    const auto end = text.find_last_not_of(" \n\t");
    return text.substr(begin, end - begin + 1);
}

} // namespace

TextComposerScreen::TextComposerScreen(Host& host,
                                       viewmodel::BaseViewModel& view_model,
                                       app::AssetManager& assets,
                                       Options options)
    : BaseScreen(host, view_model, assets), options_(std::move(options)) {
    init();
}

std::vector<view::widgets::HelpRow> TextComposerScreen::help_rows() const {
    return {
        {"Type", "Write; Enter starts a new line"},
        {"Fn+arrows", "Move the cursor"},
        {"Tab", "Go to " + options_.action + " (and back)"},
        {"Enter on " + options_.action, options_.action},
        {"Sym+key", "Symbols printed in blue"},
        {"Esc", "Cancel (asks first)"},
    };
}

void TextComposerScreen::build_content(lv_obj_t* content) {
    auto& styles = view::Styles::get();
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(content, 4, 0);
    lv_obj_set_style_pad_row(content, 3, 0);

    if (!options_.context.empty()) {
        auto* context = lv_label_create(content);
        lv_label_set_text(context, options_.context.c_str());
        lv_obj_set_width(context, LV_PCT(100));
        lv_label_set_long_mode(context, LV_LABEL_LONG_DOT);
        lv_obj_set_height(context, lv_font_get_line_height(styles.fonts().meta) * 2);
        lv_obj_set_style_text_font(context, styles.fonts().meta, 0);
        lv_obj_add_style(context, styles.muted(), 0);
    }

    field_ = std::make_unique<view::widgets::TextField>(content, options_.placeholder, 60, kMaxLength);
    lv_obj_set_flex_grow(field_->obj(), 1);
    field_->set_text(options_.initial_text);

    auto* row = lv_obj_create(content);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    button_ = lv_obj_create(row);
    lv_obj_remove_style_all(button_);
    lv_obj_set_size(button_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(button_, 12, 0);
    lv_obj_set_style_pad_ver(button_, 2, 0);
    lv_obj_set_style_radius(button_, 3, 0);
    lv_obj_set_style_border_width(button_, 1, 0);
    lv_obj_set_style_border_color(button_, styles.colors().border, 0);
    lv_obj_clear_flag(button_, LV_OBJ_FLAG_SCROLLABLE);
    button_label_ = lv_label_create(button_);
    lv_label_set_text(button_label_, options_.action.c_str());
    lv_obj_set_style_text_font(button_label_, styles.fonts().item, 0);
    lv_obj_add_style(button_label_, styles.text(), 0);

    set_footer("Tab to " + options_.action + "  Enter new line  Esc cancel  ? keys");
    focus_button(false);
}

void TextComposerScreen::focus_button(bool focused) {
    auto& styles = view::Styles::get();
    on_button_ = focused;
    field_->set_focused(!focused);
    lv_obj_set_style_bg_color(button_, styles.colors().primary, 0);
    lv_obj_set_style_bg_opa(button_, focused ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(button_, focused ? styles.colors().primary : styles.colors().border, 0);
    lv_obj_set_style_text_color(button_label_, focused ? styles.colors().background : styles.colors().text, 0);
}

void TextComposerScreen::send() {
    const auto text = trim(field_->text());
    if (text.empty()) {
        host().toast("Write something first", ToastKind::Warning);
        focus_button(false);
        return;
    }
    if (!options_.submit) return;
    busy_ = true;
    lv_label_set_text(button_label_, "Sending...");
    set_footer("sending...");
    options_.submit(text, guarded([this](const lemmy::Error* error) {
        busy_ = false;
        lv_label_set_text(button_label_, options_.action.c_str());
        set_footer("Tab to " + options_.action + "  Enter new line  Esc cancel  ? keys");
        if (error) {
            host().toast(error->message, ToastKind::Error);
            return;
        }
        host().pop();
    }));
}

bool TextComposerScreen::handle_key(uint32_t key) {
    if (busy_) return true;
    if (picker_.is_open()) return picker_.handle_key(key);

    if (key == LV_KEY_ESC) {
        if (trim(field_->text()) == trim(options_.initial_text)) return false;  // nothing to lose: go back
        picker_.open("Discard this draft?", {"Keep writing", "Discard"}, 0, [this](int choice) {
            if (choice == 1) host().pop();
        });
        return true;
    }
    if (key == LV_KEY_NEXT || key == LV_KEY_PREV) {
        focus_button(!on_button_);
        return true;
    }
    if (on_button_) {
        if (key == LV_KEY_ENTER) {
            send();
            return true;
        }
        if (key == LV_KEY_UP || key == LV_KEY_LEFT || key == LV_KEY_BACKSPACE) {
            focus_button(false);
            return true;
        }
        // Typing on the button goes back to the text.
        if (key >= 0x20 && key < 0x7f) {
            focus_button(false);
            return field_->handle_key(key);
        }
        return true;
    }
    if (key == LV_KEY_DOWN) {
        // Down from the last line moves to the button.
        const auto before = lv_textarea_get_cursor_pos(field_->obj());
        field_->handle_key(key);
        if (lv_textarea_get_cursor_pos(field_->obj()) == before) focus_button(true);
        return true;
    }
    field_->handle_key(key);
    return true;
}

} // namespace screen
