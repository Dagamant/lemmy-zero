/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "types.h"

#include <map>
#include <string>
#include <vector>

namespace model {

enum class NsfwMode { Hide, Blur, Show };

const char* to_string(NsfwMode mode);       // "hide", "blur", "show"
const char* label(NsfwMode mode);           // for the settings screen

// User preferences persisted in the config file.
struct Settings {
    bool dark_mode = false;
    std::string instance_url;  // empty until the user picks an instance
    lemmy::ListingType listing = lemmy::ListingType::All;
    lemmy::PostSort post_sort = lemmy::PostSort::Hot;
    lemmy::CommentSort comment_sort = lemmy::CommentSort::Hot;
    bool hide_read = false;    // skip posts already read (logged in only)
    // NSFW posts: left out of feeds, shown with the image hidden until
    // asked for, or shown like any other post.
    NsfwMode nsfw = NsfwMode::Blur;
    // Client-side filters: posts whose title or body contains a keyword
    // (case-insensitive), or that link to a site, are left out of feeds.
    std::vector<std::string> filter_keywords;
    std::vector<std::string> filter_sites;
    // Favourite communities (actor ids), listed first in subscriptions.
    std::vector<std::string> favourites;
    // Sort remembered per community feed (actor id -> sort).
    std::map<std::string, lemmy::PostSort> community_sorts;

    bool is_favourite(const std::string& actor_id) const;
    // Adds or removes; returns the new state.
    bool toggle_favourite(const std::string& actor_id);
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
