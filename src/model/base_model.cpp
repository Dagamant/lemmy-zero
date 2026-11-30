/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "base_model.h"

#include <algorithm>

namespace model {

const char* to_string(NsfwMode mode) {
    switch (mode) {
        case NsfwMode::Hide: return "hide";
        case NsfwMode::Blur: return "blur";
        case NsfwMode::Show: return "show";
    }
    return "blur";
}

const char* label(NsfwMode mode) {
    switch (mode) {
        case NsfwMode::Hide: return "Hide";
        case NsfwMode::Blur: return "Hide images";
        case NsfwMode::Show: return "Show";
    }
    return "";
}

bool Settings::is_favourite(const std::string& actor_id) const {
    return std::find(favourites.begin(), favourites.end(), actor_id) != favourites.end();
}

bool Settings::toggle_favourite(const std::string& actor_id) {
    auto it = std::find(favourites.begin(), favourites.end(), actor_id);
    if (it != favourites.end()) {
        favourites.erase(it);
        return false;
    }
    favourites.push_back(actor_id);
    return true;
}


const char* BaseModel::app_title() const {
    return "Lemmy Zero";
}

bool BaseModel::dark_mode() const {
    return settings_.dark_mode;
}

void BaseModel::set_dark_mode(bool enabled) {
    settings_.dark_mode = enabled;
}

void BaseModel::toggle_dark_mode() {
    settings_.dark_mode = !settings_.dark_mode;
}

} // namespace model
