/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_model.h"

#include <string>

namespace app {

// INI-style config:
//
//   [application]
//   dark_mode=yes
//
//   [lemmy]
//   instance=https://lemmy.world
//   feed=All
//   sort=Hot
//   comment_sort=Hot
//
// Unknown keys are ignored on load. Invalid values keep their defaults.
bool load_application_config(const std::string& path,
                             model::Settings& settings,
                             std::string& error);
bool save_application_config(const std::string& path,
                             const model::Settings& settings,
                             std::string& error);

} // namespace app
