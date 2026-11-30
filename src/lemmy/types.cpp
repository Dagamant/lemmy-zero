/*
 * SPDX-License-Identifier: MIT
 */

#include "types.h"

#include <cstdio>

#include <array>
#include <utility>

namespace lemmy {
namespace {

struct PostSortName {
    PostSort value;
    const char* wire;
    const char* label;
};

constexpr std::array<PostSortName, 16> kPostSorts = {{
    {PostSort::Active, "Active", "Active"},
    {PostSort::Hot, "Hot", "Hot"},
    {PostSort::New, "New", "New"},
    {PostSort::Old, "Old", "Old"},
    {PostSort::Scaled, "Scaled", "Scaled"},
    {PostSort::Controversial, "Controversial", "Controversial"},
    {PostSort::MostComments, "MostComments", "Most comments"},
    {PostSort::NewComments, "NewComments", "New comments"},
    {PostSort::TopHour, "TopHour", "Top hour"},
    {PostSort::TopSixHour, "TopSixHour", "Top 6 hours"},
    {PostSort::TopTwelveHour, "TopTwelveHour", "Top 12 hours"},
    {PostSort::TopDay, "TopDay", "Top day"},
    {PostSort::TopWeek, "TopWeek", "Top week"},
    {PostSort::TopMonth, "TopMonth", "Top month"},
    {PostSort::TopYear, "TopYear", "Top year"},
    {PostSort::TopAll, "TopAll", "Top all time"},
}};

struct CommentSortName {
    CommentSort value;
    const char* wire;
};

constexpr std::array<CommentSortName, 5> kCommentSorts = {{
    {CommentSort::Hot, "Hot"},
    {CommentSort::Top, "Top"},
    {CommentSort::New, "New"},
    {CommentSort::Old, "Old"},
    {CommentSort::Controversial, "Controversial"},
}};

std::string host_of(const std::string& actor_id) {
    auto start = actor_id.find("://");
    start = start == std::string::npos ? 0 : start + 3;
    const auto end = actor_id.find('/', start);
    return actor_id.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

} // namespace

const char* to_string(ListingType value) {
    switch (value) {
        case ListingType::Subscribed: return "Subscribed";
        case ListingType::Local: return "Local";
        case ListingType::All: return "All";
    }
    return "All";
}

const char* to_string(PostSort value) {
    for (const auto& entry : kPostSorts) {
        if (entry.value == value) return entry.wire;
    }
    return "Hot";
}

const char* label(PostSort value) {
    for (const auto& entry : kPostSorts) {
        if (entry.value == value) return entry.label;
    }
    return "Hot";
}

const char* to_string(CommentSort value) {
    for (const auto& entry : kCommentSorts) {
        if (entry.value == value) return entry.wire;
    }
    return "Hot";
}

const char* label(CommentSort value) {
    return to_string(value);
}

std::optional<ListingType> listing_type_from_string(const std::string& value) {
    for (auto type : {ListingType::Subscribed, ListingType::Local, ListingType::All}) {
        if (value == to_string(type)) return type;
    }
    return std::nullopt;
}

std::optional<PostSort> post_sort_from_string(const std::string& value) {
    for (const auto& entry : kPostSorts) {
        if (value == entry.wire) return entry.value;
    }
    return std::nullopt;
}

std::optional<CommentSort> comment_sort_from_string(const std::string& value) {
    for (const auto& entry : kCommentSorts) {
        if (value == entry.wire) return entry.value;
    }
    return std::nullopt;
}

const std::vector<PostSort>& post_sorts() {
    static const std::vector<PostSort> sorts = [] {
        std::vector<PostSort> out;
        for (const auto& entry : kPostSorts) out.push_back(entry.value);
        return out;
    }();
    return sorts;
}

const std::vector<CommentSort>& comment_sorts() {
    static const std::vector<CommentSort> sorts = [] {
        std::vector<CommentSort> out;
        for (const auto& entry : kCommentSorts) out.push_back(entry.value);
        return out;
    }();
    return sorts;
}

std::string Person::handle() const {
    if (local || actor_id.empty()) return name;
    return name + "@" + host_of(actor_id);
}

std::string Community::handle() const {
    if (local || actor_id.empty()) return name;
    return name + "@" + host_of(actor_id);
}

int Comment::depth() const {
    int dots = 0;
    for (char c : path) {
        if (c == '.') ++dots;
    }
    return dots > 0 ? dots - 1 : 0;
}

std::optional<int64_t> Comment::parent_id() const {
    // "0.<parent>.<self>" -> parent; "0.<self>" -> none
    const auto last = path.rfind('.');
    if (last == std::string::npos || last == 0) return std::nullopt;
    const auto prev = path.rfind('.', last - 1);
    const auto start = prev == std::string::npos ? 0 : prev + 1;
    const auto token = path.substr(start, last - start);
    if (token.empty() || token == "0") return std::nullopt;
    try {
        return std::stoll(token);
    } catch (...) {
        return std::nullopt;
    }
}

const char* to_string(SearchType value) {
    switch (value) {
        case SearchType::Posts: return "Posts";
        case SearchType::Comments: return "Comments";
        case SearchType::Communities: return "Communities";
        case SearchType::Users: return "Users";
    }
    return "Posts";
}

const char* label(SearchType value) {
    return to_string(value);
}

int64_t Comment::root_id() const {
    // "0.<root>.<...>" -> root
    const auto first = path.find('.');
    if (first == std::string::npos) return id;
    const auto second = path.find('.', first + 1);
    const auto token = path.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1);
    try {
        return token.empty() ? id : std::stoll(token);
    } catch (...) {
        return id;
    }
}

bool Site::version_at_least(int major, int minor, int patch) const {
    int parts[3] = {0, 0, 0};
    if (std::sscanf(version.c_str(), "%d.%d.%d", &parts[0], &parts[1], &parts[2]) < 2) return true;
    const int want[3] = {major, minor, patch};
    for (int i = 0; i < 3; ++i) {
        if (parts[i] != want[i]) return parts[i] > want[i];
    }
    return true;
}

} // namespace lemmy
