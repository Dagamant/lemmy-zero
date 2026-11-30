/*
 * SPDX-License-Identifier: MIT
 */

#include "content_filter.h"

#include <algorithm>
#include <cctype>

namespace lemmy {
namespace {

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string trimmed(const std::string& value) {
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t");
    return value.substr(first, last - first + 1);
}

} // namespace

ContentFilter::ContentFilter(const std::vector<std::string>& keywords, const std::vector<std::string>& sites,
                             bool hide_nsfw)
    : hide_nsfw_(hide_nsfw) {
    for (const auto& keyword : keywords) {
        auto value = lower(trimmed(keyword));
        if (!value.empty()) keywords_.push_back(std::move(value));
    }
    for (const auto& site : sites) {
        // Accept "example.com", "https://example.com/path" or "*.example.com".
        auto value = site.find("://") != std::string::npos ? host_of(site) : lower(trimmed(site));
        if (value.rfind("*.", 0) == 0) value = value.substr(2);
        if (const auto slash = value.find('/'); slash != std::string::npos) value = value.substr(0, slash);
        if (!value.empty()) sites_.push_back(std::move(value));
    }
}

std::string ContentFilter::host_of(const std::string& url) {
    auto start = url.find("://");
    start = start == std::string::npos ? 0 : start + 3;
    auto end = url.find_first_of("/?#", start);
    auto host = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (const auto at = host.rfind('@'); at != std::string::npos) host = host.substr(at + 1);
    if (const auto colon = host.find(':'); colon != std::string::npos) host = host.substr(0, colon);
    return lower(host);
}

bool ContentFilter::hides(const Post& post) const {
    if (hide_nsfw_ && (post.nsfw || post.community.nsfw)) return true;
    if (!keywords_.empty()) {
        const auto title = lower(post.name);
        const auto body = lower(post.body);
        for (const auto& keyword : keywords_) {
            if (title.find(keyword) != std::string::npos || body.find(keyword) != std::string::npos) return true;
        }
    }
    if (!sites_.empty() && !post.url.empty()) {
        const auto host = host_of(post.url);
        for (const auto& site : sites_) {
            if (host == site) return true;
            if (host.size() > site.size() && host.compare(host.size() - site.size(), site.size(), site) == 0 &&
                host[host.size() - site.size() - 1] == '.') {
                return true;
            }
        }
    }
    return false;
}

} // namespace lemmy
