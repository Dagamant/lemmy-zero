/*
 * SPDX-License-Identifier: MIT
 *
 * Plain data types for the subset of the Lemmy v3 API that Lemmy Zero uses.
 * Fields are trimmed to what the UI shows; see docs/LEMMY_API.md.
 * This module has no LVGL dependency.
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace lemmy {

enum class ListingType { Subscribed, Local, All };

enum class PostSort {
    Active, Hot, New, Old, Scaled, Controversial, MostComments, NewComments,
    TopHour, TopSixHour, TopTwelveHour, TopDay, TopWeek, TopMonth, TopYear, TopAll
};

enum class CommentSort { Hot, Top, New, Old, Controversial };

enum class SubscribedState { NotSubscribed, Pending, Subscribed };

// Wire names ("Hot", "TopDay", ...) and short labels for the UI.
const char* to_string(ListingType value);
const char* to_string(PostSort value);
const char* to_string(CommentSort value);
const char* label(PostSort value);
const char* label(CommentSort value);
std::optional<ListingType> listing_type_from_string(const std::string& value);
std::optional<PostSort> post_sort_from_string(const std::string& value);
std::optional<CommentSort> comment_sort_from_string(const std::string& value);

// Sorts offered in the picker, in display order.
const std::vector<PostSort>& post_sorts();
const std::vector<CommentSort>& comment_sorts();

struct Person {
    int64_t id{};
    std::string name;          // local username
    std::string display_name;  // may be empty
    std::string actor_id;      // federated URL
    bool local{};
    bool bot{};
    int64_t instance_id{};

    // "name" for local users, "name@host" for remote ones.
    std::string handle() const;
};

struct Community {
    int64_t id{};
    std::string name;
    std::string title;
    std::string actor_id;
    std::string description;   // markdown
    bool local{};
    bool nsfw{};
    int64_t instance_id{};
    int64_t subscribers{};
    SubscribedState subscribed{SubscribedState::NotSubscribed};

    std::string handle() const;
};

struct Post {
    int64_t id{};
    std::string name;          // title
    std::string url;           // empty for text posts
    std::string body;          // markdown, may be empty
    std::string thumbnail_url;
    std::string published;     // ISO-8601, UTC
    bool nsfw{};
    bool locked{};
    bool featured{};
    bool deleted{};
    bool removed{};
    Person creator;
    Community community;
    int64_t score{};
    int64_t upvotes{};
    int64_t downvotes{};
    int64_t comments{};
    int64_t unread_comments{};
    int my_vote{};             // -1, 0, 1
    bool saved{};
    bool read{};
};

struct Comment {
    int64_t id{};
    int64_t post_id{};
    std::string path;          // "0.12.34": root marker, ancestors, then this id
    std::string content;       // markdown
    std::string published;
    bool deleted{};
    bool removed{};
    bool distinguished{};
    Person creator;
    int64_t score{};
    int64_t child_count{};
    int my_vote{};
    bool saved{};
    // Filled when the response includes them (inbox, profiles).
    std::string post_name;
    Community community;

    int depth() const;         // 0 for top-level comments
    std::optional<int64_t> parent_id() const;
    // The top-level comment of this comment's thread (itself if top-level).
    int64_t root_id() const;
};

struct BlockedInstance {
    int64_t id{};
    std::string domain;
};

struct Site {
    std::string name;
    std::string description;
    std::string version;       // e.g. "0.19.5"
    bool downvotes_enabled{true};
    bool logged_in{};
    Person me;                 // the logged-in user (when logged_in)
    std::vector<Community> follows;  // the logged-in user's subscriptions
    std::vector<Person> blocked_people;
    std::vector<Community> blocked_communities;
    std::vector<BlockedInstance> blocked_instances;

    // True if the server version is at least major.minor.patch. Unknown or
    // unparsable versions count as new enough.
    bool version_at_least(int major, int minor, int patch) const;
};

// Inbox entries. `id` is the comment_reply / person_mention / private
// message id, which is what the mark-as-read calls take.
enum class InboxKind { Reply, Mention, Message };

struct InboxItem {
    InboxKind kind{InboxKind::Reply};
    int64_t id{};
    bool read{};
    std::string published;
    Person creator;            // who wrote the comment or message
    Comment comment;           // Reply / Mention
    // Message only.
    Person recipient;
    std::string content;
    bool deleted{};
};

struct UnreadCounts {
    int64_t replies{};
    int64_t mentions{};
    int64_t messages{};
    int64_t total() const { return replies + mentions + messages; }
};

// GET /user: a profile and one page of its posts and comments.
struct PersonDetails {
    Person person;
    std::string bio;           // markdown
    std::string published;
    int64_t post_count{};
    int64_t comment_count{};
    std::vector<Post> posts;
    std::vector<Comment> comments;
    std::vector<Community> moderates;
};

// GET /community: sidebar info.
struct CommunityDetails {
    Community community;       // includes subscribers and subscribed
    int64_t posts{};
    int64_t comments{};
    int64_t users_active_month{};
    std::string published;
    std::vector<Person> moderators;
};

enum class SearchType { Posts, Comments, Communities, Users };

const char* to_string(SearchType value);   // wire name
const char* label(SearchType value);

struct SearchResults {
    std::vector<Post> posts;
    std::vector<Comment> comments;
    std::vector<Community> communities;
    std::vector<Person> users;
    size_t size() const { return posts.size() + comments.size() + communities.size() + users.size(); }
};

struct LoginResponse {
    std::string jwt;                // empty if login needs another step
    bool registration_created{};    // application pending approval
    bool verify_email_sent{};
};

// Fields for creating or editing a post. Empty url/body are left out.
struct PostDraft {
    int64_t community_id{};
    std::string name;
    std::string url;
    std::string body;
    bool nsfw{};
};

struct UploadedImage {
    std::string url;          // where the image is served
    std::string delete_token;
};

// What a feed shows. `community_id` overrides `type`.
struct PostQuery {
    ListingType type{ListingType::All};
    PostSort sort{PostSort::Hot};
    std::optional<int64_t> community_id;
    bool saved_only{};
    std::string page_cursor;
    int limit{20};
};

struct PostPage {
    std::vector<Post> posts;
    std::string next_page;     // cursor; empty when there are no more pages
};

struct PostDetail {
    Post post;
    Community community;
};

} // namespace lemmy
