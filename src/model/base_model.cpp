/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "base_model.h"

namespace model {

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
