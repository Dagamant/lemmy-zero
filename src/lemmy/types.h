/*
 * SPDX-License-Identifier: MIT
 *
 * Plain data types for the subset of the Lemmy v3 API that Lemmy Zero uses.
 * Fields are trimmed to what the UI shows; see docs/LEMMY_API.md.
 * Not yet wired into the build (milestone M1).
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace lemmy {

enum class ListingType { Subscribed, Local, All, ModeratorView };

enum class PostSort {
    Active, Hot, New, Old, Scaled, Controversial, MostComments, NewComments,
    TopHour, TopSixHour, TopTwelveHour, TopDay, TopWeek, TopMonth, TopYear, TopAll
};

enum class CommentSort { Hot, Top, New, Old, Controversial };

enum class SubscribedState { NotSubscribed, Pending, Subscribed };

struct Person {
    int64_t id{};
    std::string name;          // local username
    std::string display_name;  // may be empty
    std::string actor_id;      // federated URL, used to derive @user@instance
    bool bot{};
};

struct Community {
    int64_t id{};
    std::string name;
    std::string title;
    std::string actor_id;
    std::string description;   // markdown, loaded lazily for the sidebar
    bool nsfw{};
    int64_t subscribers{};
    SubscribedState subscribed{SubscribedState::NotSubscribed};
};

struct Post {
    int64_t id{};
    std::string name;          // title
    std::string url;           // empty for text posts
    std::string body;          // markdown, may be empty
    std::string thumbnail_url;
    std::string published;     // ISO-8601
    bool nsfw{};
    bool locked{};
    bool featured{};
    Person creator;
    Community community;
    int64_t score{};
    int64_t comments{};
    int64_t unread_comments{};
    int my_vote{};             // -1, 0, 1
    bool saved{};
    bool read{};
    bool hidden{};
};

struct Comment {
    int64_t id{};
    int64_t post_id{};
    std::string path;          // "0.12.34" -> depth and parent
    std::string content;       // markdown
    std::string published;
    bool deleted{};
    bool removed{};
    Person creator;
    int64_t score{};
    int64_t child_count{};
    int my_vote{};
    bool saved{};

    int depth() const;         // derived from path
    std::optional<int64_t> parent_id() const;
};

struct Site {
    std::string name;
    std::string version;       // e.g. "0.19.5"
    bool downvotes_enabled{true};
    std::optional<Person> my_user;
};

struct UnreadCounts {
    int64_t replies{};
    int64_t mentions{};
    int64_t private_messages{};
    int64_t total() const { return replies + mentions + private_messages; }
};

struct PostPage {
    std::vector<Post> posts;
    std::string next_page;     // cursor; empty when there are no more pages
};

} // namespace lemmy
