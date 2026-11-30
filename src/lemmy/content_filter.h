/*
 * SPDX-License-Identifier: MIT
 *
 * Client-side feed filtering: keywords, websites and NSFW. No LVGL.
 */

#pragma once

#include "types.h"

#include <string>
#include <vector>

namespace lemmy {

class ContentFilter {
public:
    ContentFilter() = default;
    ContentFilter(const std::vector<std::string>& keywords, const std::vector<std::string>& sites, bool hide_nsfw);

    // True if the post should be left out. Keywords match the title or body,
    // case-insensitively (ASCII). A site matches the link's host or any of
    // its subdomains ("example.com" also catches "www.example.com").
    bool hides(const Post& post) const;
    bool empty() const { return keywords_.empty() && sites_.empty() && !hide_nsfw_; }

    // "https://www.Example.com/a" -> "www.example.com"
    static std::string host_of(const std::string& url);

private:
    std::vector<std::string> keywords_;  // lowercase
    std::vector<std::string> sites_;     // lowercase hosts
    bool hide_nsfw_{false};
};

} // namespace lemmy
