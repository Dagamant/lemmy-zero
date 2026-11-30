/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "types.h"

#include <string>

namespace model {

// User preferences persisted in the config file.
struct Settings {
    bool dark_mode = false;
    std::string instance_url;  // empty until the user picks an instance
    lemmy::ListingType listing = lemmy::ListingType::All;
    lemmy::PostSort post_sort = lemmy::PostSort::Hot;
    lemmy::CommentSort comment_sort = lemmy::CommentSort::Hot;
    bool hide_read = false;    // skip posts already read (logged in only)
};

class BaseModel {
public:
    const char* app_title() const;

    Settings& settings() { return settings_; }
    const Settings& settings() const { return settings_; }

    bool dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

private:
    Settings settings_;
};

} // namespace model
