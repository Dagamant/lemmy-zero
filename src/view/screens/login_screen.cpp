/*
 * SPDX-License-Identifier: MIT
 */

#include "login_screen.h"

#include "styles.h"

namespace screen {
namespace {

constexpr size_t kMaxLength = 128;
const char* kFooter = "Up/Down field  Enter next / log in  Esc back";

bool is_text_key(uint32_t key) {
    return key >= 0x20 && key < 0x7f;
}

} // namespace

LoginScreen::LoginScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(host, view_model, assets) {
    init();
}

std::string LoginScreen::title() const {
    auto* client = const_cast<LoginScreen*>(this)->host().client();
    return "Log in" + (client ? " to " + lemmy::instance_host(client->instance_url()) : std::string());
}

std::vector<view::widgets::HelpRow> LoginScreen::help_rows() const {
    return {
        {"Type", "Fill in the selected field"},
        {"Up / Down, Tab", "Change field"},
        {"Enter", "Next field, then log in"},
        {"Backspace", "Delete a character"},
        {"Esc", "Back"},
    };
}

lv_obj_t* LoginScreen::make_field(lv_obj_t* parent, const char* caption, Field field) {
    auto& styles = view::Styles::get();
    auto* row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 6, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    auto* label = lv_label_create(row);
    lv_label_set_text(label, caption);
    lv_obj_set_width(label, 70);
    lv_obj_add_style(label, styles.muted(), 0);
    lv_obj_set_style_text_font(label, styles.fonts().meta, 0);

    auto* box = lv_obj_create(row);
    lv_obj_remove_style_all(box);
    lv_obj_set_height(box, 20);
    lv_obj_set_flex_grow(box, 1);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_border_color(box, styles.colors().border, 0);
    lv_obj_set_style_radius(box, 3, 0);
    lv_obj_set_style_pad_hor(box, 5, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    auto* text = lv_label_create(box);
    lv_obj_add_style(text, styles.text(), 0);
    lv_obj_set_style_text_font(text, styles.fonts().body, 0);
    lv_label_set_long_mode(text, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(text, LV_PCT(100));
    lv_obj_align(text, LV_ALIGN_LEFT_MID, 0, 0);

    rows_[field] = row;
    boxes_[field] = box;
    labels_[field] = text;
    return row;
}

void LoginScreen::build_content(lv_obj_t* content) {
    auto& styles = view::Styles::get();
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(content, 6, 0);
    lv_obj_set_style_pad_row(content, 5, 0);

    make_field(content, "Username", kUser);
    make_field(content, "Password", kPassword);
    make_field(content, "2FA code", kTotp);
    lv_obj_add_flag(rows_[kTotp], LV_OBJ_FLAG_HIDDEN);

    message_ = lv_label_create(content);
    lv_obj_set_width(message_, LV_PCT(100));
    lv_label_set_long_mode(message_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(message_, styles.fonts().meta, 0);
    lv_obj_add_style(message_, styles.muted(), 0);
    lv_label_set_text(message_, "Username or email. Your password is sent only to this instance "
                                "and is not saved; the app keeps a login token instead.");

    set_footer(kFooter);
    for (int i = 0; i < kFieldCount; ++i) refresh_field(i);
    focus(kUser);
}

void LoginScreen::refresh_field(int field) {
    std::string shown = field == kPassword ? std::string(values_[field].size(), '*') : values_[field];
    if (field == focused_) shown += "|";
    lv_label_set_text(labels_[field], shown.c_str());
}

void LoginScreen::focus(int field) {
    auto& styles = view::Styles::get();
    const int previous = focused_;
    focused_ = field;
    for (int i = 0; i < kFieldCount; ++i) {
        lv_obj_set_style_border_color(boxes_[i], i == focused_ ? styles.colors().primary : styles.colors().border, 0);
        lv_obj_set_style_border_width(boxes_[i], i == focused_ ? 2 : 1, 0);
    }
    refresh_field(previous);
    refresh_field(focused_);
}

void LoginScreen::submit() {
    if (values_[kUser].empty()) {
        focus(kUser);
        host().toast("Enter your username or email", ToastKind::Warning);
        return;
    }
    if (values_[kPassword].empty()) {
        focus(kPassword);
        host().toast("Enter your password", ToastKind::Warning);
        return;
    }
    if (totp_needed_ && values_[kTotp].empty()) {
        focus(kTotp);
        return;
    }
    busy_ = true;
    set_footer("logging in...");
    lv_label_set_text(message_, "Logging in...");
    host().login(values_[kUser], values_[kPassword], totp_needed_ ? values_[kTotp] : "",
                 guarded([this](const lemmy::Error* error) {
                     busy_ = false;
                     set_footer(kFooter);
                     if (!error) return;  // the app opens the feed
                     if (error->code == "missing_totp_token") {
                         totp_needed_ = true;
                         lv_obj_remove_flag(rows_[kTotp], LV_OBJ_FLAG_HIDDEN);
                         lv_label_set_text(message_, "This account uses two-factor login. "
                                                     "Enter the code from your authenticator app.");
                         focus(kTotp);
                         return;
                     }
                     if (error->code == "incorrect_totp_token") {
                         values_[kTotp].clear();
                         focus(kTotp);
                     } else if (error->code == "incorrect_login") {
                         values_[kPassword].clear();
                         focus(kPassword);
                     }
                     lv_label_set_text(message_, error->message.c_str());
                     host().toast(error->message, ToastKind::Error);
                 }));
}

bool LoginScreen::handle_key(uint32_t key) {
    if (busy_) return key != LV_KEY_ESC;
    switch (key) {
        case LV_KEY_UP:
        case LV_KEY_PREV:
            focus(focused_ > 0 ? focused_ - 1 : last_field());
            return true;
        case LV_KEY_DOWN:
        case LV_KEY_NEXT:
            focus(focused_ < last_field() ? focused_ + 1 : 0);
            return true;
        case LV_KEY_BACKSPACE:
        case LV_KEY_DEL:
            if (!values_[focused_].empty()) {
                values_[focused_].pop_back();
                refresh_field(focused_);
            }
            return true;
        case LV_KEY_ENTER:
            if (focused_ < last_field()) {
                focus(focused_ + 1);
            } else {
                submit();
            }
            return true;
        default:
            break;
    }
    if (is_text_key(key) && values_[focused_].size() < kMaxLength) {
        values_[focused_] += static_cast<char>(key);
        refresh_field(focused_);
        return true;
    }
    return false;
}

} // namespace screen
