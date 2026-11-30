/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "application_config.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

namespace app {
namespace {

std::string trim(std::string value) {
    const auto is_not_space = [](unsigned char character) {
        return !std::isspace(character);
    };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), is_not_space));
    value.erase(std::find_if(value.rbegin(), value.rend(), is_not_space).base(), value.end());
    return value;
}

std::string lowercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return value;
}

bool parse_bool(const std::string& value, bool& result) {
    const auto normalized = lowercase(trim(value));
    if (normalized == "yes" || normalized == "true" || normalized == "1") {
        result = true;
        return true;
    }
    if (normalized == "no" || normalized == "false" || normalized == "0") {
        result = false;
        return true;
    }
    return false;
}

} // namespace

bool load_application_config(const std::string& path,
                             model::Settings& settings,
                             std::string& error) {
    error.clear();
    std::ifstream input(path);
    if (!input) {
        error = "could not open file";
        return false;
    }

    std::string section;
    std::string line;
    while (std::getline(input, line)) {
        line = trim(line);
        if (line.empty() || line.front() == '#' || line.front() == ';') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = lowercase(trim(line.substr(1, line.size() - 2)));
            continue;
        }
        const auto separator = line.find('=');
        if (separator == std::string::npos) {
            continue;
        }
        const auto key = lowercase(trim(line.substr(0, separator)));
        const auto value = trim(line.substr(separator + 1));

        if (section == "application" && key == "dark_mode") {
            parse_bool(value, settings.dark_mode);
        } else if (section == "lemmy" && key == "instance") {
            settings.instance_url = value;
        } else if (section == "lemmy" && key == "feed") {
            settings.listing = lemmy::listing_type_from_string(value).value_or(settings.listing);
        } else if (section == "lemmy" && key == "sort") {
            settings.post_sort = lemmy::post_sort_from_string(value).value_or(settings.post_sort);
        } else if (section == "lemmy" && key == "hide_read") {
            parse_bool(value, settings.hide_read);
        } else if (section == "lemmy" && key == "nsfw") {
            for (auto mode : {model::NsfwMode::Hide, model::NsfwMode::Blur, model::NsfwMode::Show}) {
                if (lowercase(value) == model::to_string(mode)) settings.nsfw = mode;
            }
        } else if (section == "filters" && key == "keyword" && !value.empty()) {
            settings.filter_keywords.push_back(value);
        } else if (section == "filters" && key == "site" && !value.empty()) {
            settings.filter_sites.push_back(value);
        } else if (section == "communities" && key == "favourite" && !value.empty()) {
            settings.favourites.push_back(value);
        } else if (section == "communities" && key == "sort") {
            // "<actor id> <Sort>"
            const auto space = value.rfind(' ');
            if (space != std::string::npos) {
                if (auto sort = lemmy::post_sort_from_string(trim(value.substr(space + 1)))) {
                    settings.community_sorts[trim(value.substr(0, space))] = *sort;
                }
            }
        } else if (section == "lemmy" && key == "comment_sort") {
            settings.comment_sort =
                lemmy::comment_sort_from_string(value).value_or(settings.comment_sort);
        }
    }
    return true;
}

bool save_application_config(const std::string& path,
                             const model::Settings& settings,
                             std::string& error) {
    error.clear();
    const std::filesystem::path config_path(path);
    const auto parent = config_path.parent_path();
    if (!parent.empty()) {
        std::error_code filesystem_error;
        std::filesystem::create_directories(parent, filesystem_error);
        if (filesystem_error) {
            error = "could not create parent directory: " + filesystem_error.message();
            return false;
        }
    }

    std::ofstream output(path, std::ios::trunc);
    if (!output) {
        error = "could not open file for writing";
        return false;
    }
    output << "[application]\n"
           << "dark_mode=" << (settings.dark_mode ? "yes" : "no") << "\n\n"
           << "[lemmy]\n"
           << "instance=" << settings.instance_url << "\n"
           << "feed=" << lemmy::to_string(settings.listing) << "\n"
           << "sort=" << lemmy::to_string(settings.post_sort) << "\n"
           << "comment_sort=" << lemmy::to_string(settings.comment_sort) << "\n"
           << "hide_read=" << (settings.hide_read ? "yes" : "no") << "\n"
           << "nsfw=" << model::to_string(settings.nsfw) << "\n\n"
           << "[filters]\n";
    for (const auto& keyword : settings.filter_keywords) output << "keyword=" << keyword << "\n";
    for (const auto& site : settings.filter_sites) output << "site=" << site << "\n";
    output << "\n[communities]\n";
    for (const auto& favourite : settings.favourites) output << "favourite=" << favourite << "\n";
    for (const auto& [community, sort] : settings.community_sorts) {
        output << "sort=" << community << " " << lemmy::to_string(sort) << "\n";
    }
    if (!output) {
        error = "write failed";
        return false;
    }
    return true;
}

} // namespace app
