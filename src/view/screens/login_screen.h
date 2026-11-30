/*
 * SPDX-License-Identifier: MIT
 *
 * Log in to the current instance: username or email, password, and a 2FA
 * code when the account needs one.
 */

#pragma once

#include "base_screen.h"

#include <array>
#include <string>

namespace screen {

class LoginScreen : public BaseScreen {
public:
    LoginScreen(Host& host, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool handle_key(uint32_t key) override;
    std::string title() const override;
    bool accepts_text() const override { return true; }
    std::string help_badge() const override { return "LOG IN"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    enum Field { kUser, kPassword, kTotp, kFieldCount };

    void build_content(lv_obj_t* content) override;
    lv_obj_t* make_field(lv_obj_t* parent, const char* caption, Field field);
    void focus(int field);
    void refresh_field(int field);
    void submit();
    int last_field() const { return totp_needed_ ? kTotp : kPassword; }

    std::array<std::string, kFieldCount> values_;
    std::array<lv_obj_t*, kFieldCount> rows_{};
    std::array<lv_obj_t*, kFieldCount> boxes_{};
    std::array<lv_obj_t*, kFieldCount> labels_{};
    lv_obj_t* message_{nullptr};
    int focused_{kUser};
    bool totp_needed_{false};
    bool busy_{false};
};

} // namespace screen
